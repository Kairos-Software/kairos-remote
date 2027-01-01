"""API pública que usan las apps de Kairos Remote (Windows y Android).

    POST /api/v1/enroll     Alta automática en el primer arranque. Idempotente.
    POST /api/v1/heartbeat  Señal de presencia e inventario técnico (cada 30 s).
    POST /api/v1/vincular   Verifica una cuenta e inicia sesión con ella en la app (no agrega el equipo).
    POST /api/v1/desvincular  Quita el vínculo sin cambiar la identidad.
    POST /api/v1/equipos    Lista los equipos agregados a la cuenta con sesión iniciada.
    POST /api/v1/equipos/clave  Consulta o guarda la contraseña remota de la ficha.
    GET  /salud/            Estado del servicio y de la base (para Nginx o monitoreo).

Autenticación del dispositivo: `Authorization: Bearer <64 hex>`, un token aleatorio de 32 bytes
que la app genera una sola vez y guarda protegido (DPAPI en Windows, Keystore en Android). El
servidor solo conserva su SHA-256. Conocer un ID público no permite nada: no hay ninguna
operación que acepte un ID como credencial.

Cuerpo: objeto JSON de hasta 16 KiB. El inventario ignora campos desconocidos.
"""
import hmac
import ipaddress
import json
from datetime import timedelta
from uuid import UUID
import re

from cryptography.fernet import InvalidToken
from django.conf import settings
from django.contrib.auth import authenticate
from django.db import DatabaseError, connection, transaction
from django.db.models import Q
from django.http import Http404, HttpResponse, JsonResponse
from django.utils import timezone
from django.views.decorators.csrf import csrf_exempt
from django.views.decorators.debug import sensitive_variables
from django.views.decorators.http import require_GET, require_POST

from relay.models import Sesion
from dispositivos import servicios
from dispositivos.models import Equipo, ServerConfig, online_cutoff
from dispositivos.management_views import PLATFORMS, package, package_version
from dispositivos.secretos import audit_device_password, audit_link, audit_password, cipher

MAX_CUERPO = 16 * 1024
TOKEN = re.compile(r'^Bearer ([0-9a-f]{64})$')
CONTROL = re.compile(r'[\x00-\x1f\x7f]')
LIMITES_TEXTO = {'nombre_equipo': 128, 'version_sistema': 128, 'version_kairos': 32, 'procesador': 128, 'memoria': 32,
                 'fabricante': 64, 'modelo': 128, 'usuario_actual': 64, 'numero_serie': 128, 'numero_parte': 128,
                 'office': 255}
MAX_DISCOS, MAX_PARTICIONES, MAX_USUARIOS = 16, 32, 32
MAX_BYTES = 2 ** 63 - 1
SISTEMAS = {c for c, _ in Equipo.SISTEMAS}
ARQUITECTURAS = {c for c, _ in Equipo.ARQUITECTURAS}


def _respuesta(codigo_http, **datos):
    respuesta = JsonResponse(datos, status=codigo_http)
    respuesta['Cache-Control'] = 'no-store'
    return respuesta


def _error(codigo_http, codigo):
    return _respuesta(codigo_http, error=codigo)


def ip_cliente(request):
    remota = request.META.get('REMOTE_ADDR', '')
    if remota in settings.KAIROS['PROXIES_CONFIABLES']:
        remota = request.META.get('HTTP_X_REAL_IP', remota)
    try:
        return str(ipaddress.ip_address(remota))
    except ValueError:
        return None


def _token(request):
    coincidencia = TOKEN.fullmatch(request.META.get('HTTP_AUTHORIZATION', ''))
    return bytes.fromhex(coincidencia.group(1)) if coincidencia else None


def _texto(valor, maximo, vacio=True):
    if not isinstance(valor, str) or len(valor) > maximo or CONTROL.search(valor):
        return None
    valor = valor.strip()
    return valor if valor or vacio else None


def _bytes(valor):
    return valor if isinstance(valor, int) and not isinstance(valor, bool) and 0 <= valor <= MAX_BYTES else None


def _usuarios(valor):
    """Lista de nombres sin repetir, o None si no es válida."""
    if not isinstance(valor, list) or len(valor) > MAX_USUARIOS:
        return None
    nombres = []
    for u in valor:
        u = _texto(u, 64, vacio=False)
        if u is None:
            return None
        if u not in nombres:
            nombres.append(u)
    return nombres


def _discos(valor):
    """Discos normalizados (solo las claves conocidas), o None si algo no es válido."""
    if not isinstance(valor, list) or len(valor) > MAX_DISCOS:
        return None
    discos = []
    for d in valor:
        if not isinstance(d, dict) or set(d) - {'modelo', 'bus', 'capacidad', 'particiones'}:
            return None
        modelo, bus = _texto(d.get('modelo', ''), 128), _texto(d.get('bus', ''), 16)
        capacidad = _bytes(d.get('capacidad', 0))
        particiones = d.get('particiones', [])
        if None in (modelo, bus, capacidad) or not isinstance(particiones, list) or len(particiones) > MAX_PARTICIONES:
            return None
        normales = []
        for p in particiones:
            if not isinstance(p, dict) or set(p) - {'unidad', 'etiqueta', 'sistema_archivos', 'total', 'libre'}:
                return None
            unidad, etiqueta = _texto(p.get('unidad', ''), 16), _texto(p.get('etiqueta', ''), 64)
            sistema = _texto(p.get('sistema_archivos', ''), 16)
            total, libre = _bytes(p.get('total', 0)), _bytes(p.get('libre', 0))
            if None in (unidad, etiqueta, sistema, total, libre) or libre > total:
                return None
            normales.append({'unidad': unidad, 'etiqueta': etiqueta, 'sistema_archivos': sistema,
                             'total': total, 'libre': libre})
        discos.append({'modelo': modelo, 'bus': bus, 'capacidad': capacidad, 'particiones': normales})
    return discos


def _inventario(request):
    """Devuelve (inventario, error). Valida tipos, longitudes y valores permitidos."""
    if len(request.body) > MAX_CUERPO:
        return None, (413, 'cuerpo_demasiado_grande')
    if not request.body:
        return {}, None
    try:
        datos = json.loads(request.body.decode('utf-8'))
    except (ValueError, RecursionError):
        return None, (400, 'json_invalido')
    if not isinstance(datos, dict):
        return None, (400, 'json_invalido')
    inventario = {}
    if 'bateria' in datos:
        level = datos['bateria']
        if level is not None and (type(level) is not int or not 0 <= level <= 100):
            return None, (400, 'campo_invalido:bateria')
        inventario['bateria'] = level
    if 'cargando' in datos:
        charging = datos['cargando']
        if charging is not None and not isinstance(charging, bool):
            return None, (400, 'campo_invalido:cargando')
        inventario['cargando'] = charging
    for campo in ('inicio_automatico', 'acceso_configurado'):
        if campo in datos:
            if not isinstance(datos[campo], bool):
                return None, (400, f'campo_invalido:{campo}')
            inventario[campo] = datos[campo]
    for campo, maximo in LIMITES_TEXTO.items():
        if campo in datos:
            valor = datos[campo]
            if not isinstance(valor, str) or len(valor) > maximo or CONTROL.search(valor):
                return None, (400, f'campo_invalido:{campo}')
            inventario[campo] = valor.strip()
    for campo, permitidos in (('sistema', SISTEMAS), ('arquitectura', ARQUITECTURAS)):
        if campo in datos:
            if not isinstance(datos[campo], str) or datos[campo] not in permitidos:
                return None, (400, f'campo_invalido:{campo}')
            inventario[campo] = datos[campo]
    for campo, validar in (('usuarios', _usuarios), ('discos', _discos)):
        if campo in datos:
            valor = validar(datos[campo])
            if valor is None:
                return None, (400, f'campo_invalido:{campo}')
            inventario[campo] = valor
    return inventario, None


@csrf_exempt  # sin sesión ni cookies: la autenticación es el token del dispositivo
@require_POST
def enroll(request):
    ip = ip_cliente(request)
    clave_alta = settings.KAIROS['CLAVE_ALTA']
    if clave_alta and not hmac.compare_digest(request.META.get('HTTP_X_KAIROS_ALTA', ''), clave_alta):
        return _error(403, 'clave_de_alta_incorrecta')
    token = _token(request)
    if token is None:
        return _error(401, 'token_invalido')
    inventario, error = _inventario(request)
    if error:
        return _error(*error)
    try:
        if not servicios.permitir(f'alta:{ip}', settings.KAIROS['ALTAS_POR_HORA_IP'], 3600):
            return _error(429, 'demasiadas_altas')
        equipo, nuevo = servicios.alta(token, inventario, ip)
    except servicios.EquipoDadoDeBaja:
        return _error(403, 'equipo_dado_de_baja')
    except (servicios.SinCodigoDisponible, DatabaseError):
        return _error(503, 'servicio_no_disponible')
    return _respuesta(201 if nuevo else 200, codigo=equipo.codigo, nuevo=nuevo,
                      intervalo=ServerConfig.interval(), cuenta=equipo.sesion_cuenta.get_username() if equipo.sesion_cuenta_id else '')


@csrf_exempt
@require_POST
def heartbeat(request):
    ip = ip_cliente(request)
    token = _token(request)
    if token is None:
        return _error(401, 'token_invalido')
    inventario, error = _inventario(request)
    if error:
        return _error(*error)
    try:
        if not servicios.permitir(f'senal:{ip}', settings.KAIROS['SENALES_POR_MINUTO_IP'], 60):
            return _error(429, 'demasiadas_senales')
        equipo = servicios.buscar_por_token(token)
        if equipo is None:
            return _error(403, 'equipo_desconocido')
        servicios.senal(equipo, inventario, ip)
    except servicios.EquipoDadoDeBaja:
        return _error(403, 'equipo_dado_de_baja')
    except DatabaseError:
        return _error(503, 'servicio_no_disponible')
    return _respuesta(200, codigo=equipo.codigo, intervalo=ServerConfig.interval(),
                      cuenta=equipo.sesion_cuenta.get_username() if equipo.sesion_cuenta_id else '')


@csrf_exempt
@require_POST
@sensitive_variables()
def vincular(request):
    return _link(request, True)


@csrf_exempt
@require_POST
def desvincular(request):
    return _link(request, False)


@sensitive_variables()
def _link(request, link):
    token = _token(request)
    if token is None:
        return _error(401, 'token_invalido')
    try:
        equipo = servicios.buscar_por_token(token)
        if equipo is None:
            return _error(401, 'token_invalido')
        if equipo.baja:
            return _error(403, 'equipo_dado_de_baja')
        user = None
        if len(request.body) > MAX_CUERPO:
            return _error(413, 'cuerpo_demasiado_grande')
        if link or request.body:
            try:
                data = json.loads(request.body.decode('utf-8'))
            except (ValueError, RecursionError):
                return _error(400, 'json_invalido')
            if not link and data != {}:
                return _error(400, 'json_invalido')
        if link:
            if not isinstance(data, dict) or set(data) != {'usuario', 'clave'}:
                return _error(400, 'json_invalido')
            for field, limit in [('usuario', 150), ('clave', 128)]:
                value = data[field]
                if (not isinstance(value, str) or not 1 <= len(value) <= limit
                        or re.search(r'[\x00\ud800-\udfff]', value)):
                    return _error(400, 'json_invalido')
            if not servicios.permitir(f'vincular:ip:{ip_cliente(request)}', 10, 600) or not servicios.permitir(
                    f'vincular:equipo:{equipo.pk}', 10, 600):
                return _error(429, 'demasiados_intentos')
            user = authenticate(username=data['usuario'], password=data['clave'])
            if not user or not user.is_active:
                return _error(403, 'credenciales')
        # Entrada 048: iniciar sesión ya no agrega el equipo a la cuenta («Agregar este equipo» en la app).
        if not Equipo.objects.activos().filter(pk=equipo.pk).update(sesion_cuenta=user):
            return _error(403, 'equipo_dado_de_baja')
        result = dict(codigo=equipo.codigo, intervalo=ServerConfig.interval(),
                      cuenta=user.get_username() if user else '')
        if user:
            result['nombre'] = user.get_full_name() or user.get_username()
        return _respuesta(200, **result)
    except DatabaseError:
        return _error(503, 'servicio_no_disponible')


@csrf_exempt
@require_POST
@sensitive_variables()
def equipos(request, password=False, link=False):
    token = _token(request)
    if token is None:
        return _error(401, 'token_invalido')
    # Completar la lectura acotada antes de comprobar el vínculo, que puede cambiar durante el envío.
    body = request.read(MAX_CUERPO + 1)
    try:
        source = Equipo.objects.select_related('sesion_cuenta').only(
            'codigo', 'sesion_cuenta__username', 'sesion_cuenta__is_active', 'sesion_cuenta__is_superuser', 'baja'
        ).filter(token_hash=servicios.hash_token(token)).first()
        if not source:
            return _error(401, 'token_invalido')
        if source.baja or not source.sesion_cuenta_id or not source.sesion_cuenta.is_active:
            return _error(403, 'sin_cuenta')
        if not servicios.permitir(f'equipos:{source.pk}', 30, 60):
            return _error(429, 'demasiadas_solicitudes')
        if len(body) > MAX_CUERPO:
            return _error(413, 'cuerpo_demasiado_grande')
        try:
            data = json.loads(body.decode('utf-8'))
        except (ValueError, RecursionError):
            return _error(400, 'json_invalido')
        if not isinstance(data, dict):
            return _error(400, 'json_invalido')
        if password:
            return _device_password(source, data)
        if link:
            return _device_link(source, data)
        # Entrada 044: {"version": 2} agrega «vinculado» y «cuenta» y, para el personal del panel, todos los
        # equipos. {} queda igual: la app 0.5.1 exige exactamente los 13 campos de la entrada 042.
        if data == {}:
            return _respuesta(200, equipos=_account_devices(source))
        if (not set(data) <= {'version', 'todos'} or type(data.get('version')) is not int or data['version'] != 2
                or type(data.get('todos', False)) is not bool):
            return _error(400, 'json_invalido')
        # Entrada 045: cada usuario ve sus equipos; solo un administrador, si lo pide, ve todos.
        everything = data.get('todos', False) and _admin(source)
        devices = _account_devices(source, version=2, everything=everything)
        if 'todos' not in data:  # la app 0.5.2 no acepta claves nuevas en la respuesta
            return _respuesta(200, version=2, equipos=devices)
        return _respuesta(200, version=2, administrador=_admin(source), equipos=devices)
    except DatabaseError:
        return _error(503, 'servicio_no_disponible')


def _admin(source):
    """Entrada 045: solo un administrador (superusuario o del rol Administrador) llega a equipos ajenos."""
    user = source.sesion_cuenta
    return user.is_superuser or user.groups.filter(name='Administrador').exists()


def _account_devices(source, version=1, everything=False):
    now = timezone.now()
    devices = Equipo.objects.activos()
    if not everything:
        devices = devices.filter(cuenta_id=source.sesion_cuenta_id)
    devices = devices.annotate(online=Q(ultima_senal__isnull=False, ultima_senal__gte=online_cutoff(now)),
                               mine=Q(cuenta_id__isnull=False, cuenta_id=source.sesion_cuenta_id))  # sin NULL
    order = ('-online', 'nombre_equipo', 'codigo') if version == 1 else ('-mine', '-online', 'nombre_equipo', 'codigo')
    # Reservar una plaza al solicitante incluso si hay más de 500 equipos.
    selected = devices.annotate(requester=Q(pk=source.pk)).order_by('-requester', *order).values('pk')[:500]
    rows = devices.filter(pk__in=selected).order_by(*order).select_related('cliente', 'cuenta').annotate(
        has_password=~Q(remoto_cifrado=b'')).only(
            'codigo', 'nombre_equipo', 'alias', 'sistema', 'version_sistema', 'cliente__apellido',
            'cliente__nombre', 'en_linea_desde', 'ultima_senal', 'bateria', 'cargando', 'version_kairos',
            'cuenta_id', 'cuenta__username')

    def seconds(start):
        return max(0, int((now - start).total_seconds())) if start else None

    result = []
    for row in rows:
        item = dict(codigo=row.codigo, nombre=row.nombre_equipo, alias=row.alias, sistema=row.sistema,
                    version_sistema=row.version_sistema, cliente=row.cliente.nombre_completo if row.cliente else '',
                    en_linea=row.online, en_linea_segundos=seconds(row.en_linea_desde) if row.online else None,
                    ultima_senal_segundos=seconds(row.ultima_senal), bateria=row.bateria, cargando=row.cargando,
                    tiene_clave=row.has_password, version_kairos=row.version_kairos)
        if version == 2:
            item['vinculado'] = row.cuenta_id == source.sesion_cuenta_id
            item['cuenta'] = row.cuenta.get_username() if row.cuenta_id else ''
        result.append(item)
    return result


@sensitive_variables()
@transaction.atomic
def _device_password(source, data):
    code, action = data.get('codigo'), data.get('accion')
    if type(code) is not int or not 100000000 <= code <= 999999999 or action not in ('ver', 'guardar'):
        return _error(400, 'json_invalido')
    fields = {'codigo', 'accion'}
    if action == 'guardar':
        fields.add('clave')
        value = data.get('clave')
        if not isinstance(value, str) or len(value) > 128 or re.search(r'[\x00\ud800-\udfff]', value):
            return _error(400, 'json_invalido')
    if set(data) != fields:
        return _error(400, 'json_invalido')

    # Bloquear ambos equipos en orden estable también ante consultas cruzadas. Un administrador llega a cualquier
    # equipo activo (entrada 045); los demás, a los agregados a su cuenta y al propio (entrada 048).
    user = source.sesion_cuenta
    rows = Equipo.objects.activos().filter(Q(pk=source.pk) | Q(codigo=code)).order_by('pk').select_for_update().only(
        'codigo', 'remoto_cifrado', 'cuenta_id')
    devices = {row.codigo: row for row in rows}
    if not any(row.pk == source.pk for row in devices.values()):
        return _error(403, 'sin_cuenta')
    target = devices.get(code)
    # Entrada 058: guardar la contraseña con la que este equipo acaba de entrar al otro (el relay registró la sesión
    # pedida con la prueba y el equipo la aceptó, así que la contraseña es correcta), aunque no sea de su cuenta.
    probada = target is not None and action == 'guardar' and bool(value) and Sesion.objects.filter(
        tecnico_id=source.pk, receptor_id=target.pk, con_contrasena=True,
        aceptada__gte=timezone.now() - timedelta(hours=12)).exists()
    if target is None or not (target.pk == source.pk or target.cuenta_id == user.pk or _admin(source) or probada):
        return _error(404, 'equipo_desconocido')
    permission = 'dispositivos.ver_contrasenas' if action == 'ver' else 'dispositivos.change_equipo'
    if not probada and not user.has_perm(permission):
        return _error(403, 'sin_permiso')
    try:
        if action == 'ver':
            value = cipher().decrypt(bytes(target.remoto_cifrado)).decode() if target.remoto_cifrado else ''
            audit_password(user, target, 'remoto')
            return _respuesta(200, clave=value)
        target.remoto_cifrado = cipher().encrypt(value.encode()) if value else b''
        target.save(update_fields=['remoto_cifrado'])
        audit_password(user, target, 'remoto', 'Guardado' if value else 'Eliminación')
        return _respuesta(200)
    except (InvalidToken, ValueError):
        return _error(503, 'no_disponible')


@sensitive_variables()
@transaction.atomic
def _device_link(source, data):
    """Agregar un equipo (también el propio) a la cuenta con sesión iniciada, o quitarlo (entradas 044 y 048)."""
    code, link = data.get('codigo'), data.get('vincular')
    if (set(data) != {'codigo', 'vincular'} or type(code) is not int or not 100000000 <= code <= 999999999
            or type(link) is not bool):
        return _error(400, 'json_invalido')
    target = Equipo.objects.activos().filter(codigo=code).select_for_update().only('codigo', 'cuenta_id').first()
    if target is None:
        return _error(404, 'equipo_desconocido')
    user = source.sesion_cuenta
    mine = target.cuenta_id == user.pk
    # Entrada 045: agregar por ID un equipo que todavía no es de ninguna cuenta; el de otra cuenta, solo un
    # administrador. Siempre con el permiso de modificar equipos.
    if not user.has_perm('dispositivos.change_equipo'):
        return _error(403, 'sin_permiso')
    if link and target.cuenta_id and not mine and not _admin(source):
        return _error(409, 'vinculado_a_otra_cuenta')
    if link and not mine:
        target.cuenta_id = user.pk
        target.save(update_fields=['cuenta'])
    elif not link and mine:
        target.cuenta_id = None
        target.save(update_fields=['cuenta'])
    audit_link(user, target, link)
    return _respuesta(200, codigo=code, vinculado=link)


@csrf_exempt
@require_POST
def actualizacion(request, descargar=False):
    """Entrada 047: la app consulta y descarga Windows o Android con su token.

    Cuerpo {"arquitectura": "x86"|"x64"|"android"}. Sin descargar: 200 {"version", "sha256", "tamano"}. Al descargar: el
    archivo tal cual, con su SHA-256 en X-Kairos-Sha256 (la app lo compara con el que pidió antes).
    """
    token = _token(request)
    if token is None:
        return _error(401, 'token_invalido')
    if len(request.body) > MAX_CUERPO:
        return _error(413, 'cuerpo_demasiado_grande')
    try:
        data = json.loads(request.body.decode('utf-8'))
    except (ValueError, RecursionError):
        return _error(400, 'json_invalido')
    if (not isinstance(data, dict) or set(data) != {'arquitectura'}
            or data['arquitectura'] not in (*PLATFORMS, 'android')):
        return _error(400, 'json_invalido')
    try:
        equipo = servicios.buscar_por_token(token)
        if equipo is None:
            return _error(401, 'token_invalido')
        if equipo.baja:
            return _error(403, 'equipo_dado_de_baja')
        if not servicios.permitir(f'actualizacion:{equipo.pk}', 10, 3600):
            return _error(429, 'demasiadas_solicitudes')
    except DatabaseError:
        return _error(503, 'servicio_no_disponible')
    arch = data['arquitectura']
    try:
        name, contenido, digest = package(arch)
    except Http404:
        return _error(404, 'sin_paquete')
    version = package_version(name)
    esperado = name == 'KairosRemote-android.apk' if arch == 'android' else name.endswith('.exe')
    if not esperado or not version:
        return _error(404, 'sin_paquete')
    if not descargar:
        return _respuesta(200, version=version, sha256=digest, tamano=len(contenido))
    respuesta = HttpResponse(contenido, content_type='application/octet-stream')
    respuesta['X-Kairos-Sha256'] = digest
    respuesta['X-Kairos-Version'] = version
    respuesta['Cache-Control'] = 'no-store'
    return respuesta


@require_GET
def salud(request):
    try:
        with connection.cursor() as cursor:
            cursor.execute('SELECT 1')
    except DatabaseError:
        return _respuesta(503, estado='sin_base')
    return _respuesta(200, estado='ok')


@csrf_exempt
@require_POST
@sensitive_variables()
def session_note(request):
    """El token identifica al equipo que abrió la sesión, incluso si aún se procesa CLOSE."""
    token = _token(request)
    if token is None:
        return _error(401, 'token_invalido')
    body = request.read(MAX_CUERPO + 1)
    if len(body) > MAX_CUERPO:
        return _error(413, 'cuerpo_demasiado_grande')
    try:
        data = json.loads(body.decode('utf-8'))
        if not isinstance(data, dict) or set(data) != {'sesion', 'nota'}:
            raise ValueError
        note = data['nota']
        if (not isinstance(data['sesion'], str) or not isinstance(note, str)
                or len(note) > 2000 or '\0' in note or not note.strip()):
            raise ValueError
        note.encode('utf-8')  # rechaza sustitutos Unicode aislados
        session = UUID(data['sesion'])
        if str(session) != data['sesion'].lower():
            raise ValueError
    except (ValueError, RecursionError):
        return _error(400, 'json_invalido')
    try:
        device = servicios.buscar_por_token(token)
        if device is None:
            return _error(401, 'token_invalido')
        if device.baja:
            return _error(403, 'equipo_dado_de_baja')
        if not Sesion.objects.filter(pk=session, tecnico=device, aceptada__isnull=False).update(nota=note):
            return _error(404, 'sesion_no_encontrada')
        return _respuesta(200, codigo=device.codigo)
    except DatabaseError:
        return _error(503, 'servicio_no_disponible')


@csrf_exempt
@require_POST
@sensitive_variables()
def access_password(request):
    """Entrada 054: la app guarda en el panel, cifrada, la contraseña de acceso que se configuró en el equipo.

    Solo el propio equipo (por su token) la escribe; un texto vacío la borra. Quien tenga el permiso «Ver
    contraseñas» y alcance sobre el equipo la ve en la ficha, como las cargadas a mano.
    """
    token = _token(request)
    if token is None:
        return _error(401, 'token_invalido')
    body = request.read(MAX_CUERPO + 1)
    if len(body) > MAX_CUERPO:
        return _error(413, 'cuerpo_demasiado_grande')
    try:
        data = json.loads(body.decode('utf-8'))
        if not isinstance(data, dict) or set(data) != {'clave'} or not isinstance(data['clave'], str):
            raise ValueError
        value = data['clave']
        if len(value.encode('utf-8')) > 128 or re.search(r'[\x00-\x1f\x7f]', value):
            raise ValueError
    except (ValueError, RecursionError, UnicodeError):
        return _error(400, 'json_invalido')
    try:
        if not servicios.permitir(f'clave-acceso:{token.hex()[:16]}', 20, 3600):
            return _error(429, 'demasiadas_solicitudes')
        device = servicios.buscar_por_token(token)
        if device is None:
            return _error(401, 'token_invalido')
        if device.baja:
            return _error(403, 'equipo_dado_de_baja')
        device.remoto_cifrado = cipher().encrypt(value.encode()) if value else b''
        device.save(update_fields=['remoto_cifrado'])
        audit_device_password(device, 'Guardado' if value else 'Eliminación')
        return _respuesta(200, codigo=device.codigo)
    except DatabaseError:
        return _error(503, 'servicio_no_disponible')
