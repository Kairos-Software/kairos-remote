"""Vistas del panel web (personal autorizado). Los permisos se verifican en cada vista del
servidor, no solo ocultando botones."""
import re

from cryptography.fernet import InvalidToken

from django.contrib import messages
from django.contrib.auth.decorators import permission_required
from django.core.exceptions import PermissionDenied
from django.core.paginator import Paginator
from django.db import connection, transaction
from django.db.models import Count, Q
from django.http import JsonResponse
from django.views.decorators.cache import never_cache
from django.views.decorators.debug import sensitive_post_parameters, sensitive_variables
from django.shortcuts import get_object_or_404, redirect, render
from django.utils import timezone
from django.views.decorators.http import require_POST

from proyecto.panel import section_required
from relay.models import Sesion

from . import alcance
from .forms import EquipoForm, FiltroEquiposForm, active_accounts
from .models import Equipo, online_cutoff
from .secretos import audit_password, cipher


@section_required('equipos')
def equipos(request):
    activos = alcance.equipos(request.user, Equipo.objects.activos().select_related('cliente'))
    contadores = {
        'registrados': activos.count(),
        'en_linea': activos.en_linea().count(),
        'sin_cliente': activos.filter(cliente__isnull=True).count(),
    }
    filtro, pagina = equipment_page(request)
    parametros = request.GET.copy()
    parametros.pop('pagina', None)  # para que los enlaces de página conserven los filtros
    return render(request, 'dispositivos/equipos.html', {
        'contadores': contadores, 'filtro': filtro, 'pagina': pagina, 'seccion': 'equipos',
        'parametros': parametros.urlencode(), 'graficos': graficos(activos, contadores),
        'cuentas': active_accounts(request.user).only('username'),
    })


def equipment_page(request):
    filtro = FiltroEquiposForm(request.GET or None, user=request.user)
    # El listado no necesita discos, cuentas del sistema ni secretos de la ficha.
    base = Equipo.objects.select_related('cliente', 'cuenta').only(
        'alias', 'nombre_equipo', 'codigo', 'baja', 'sistema', 'version_sistema', 'arquitectura',
        'ultima_senal', 'en_linea_desde', 'bateria', 'cargando',
        'cliente__apellido', 'cliente__nombre', 'cliente__numero', 'cuenta__username', 'cuenta__is_superuser')
    base = alcance.equipos(request.user, base)  # entrada 051: solo un administrador ve los de todos
    lista = base.activos()
    if filtro.is_valid():
        if filtro.cleaned_data['estado'] == 'baja':
            lista = base.filter(baja__isnull=False)
        if filtro.cleaned_data.get('mis_equipos'):
            lista = lista.filter(cuenta=request.user)
        q = filtro.cleaned_data['q'].strip()
        if q:
            cuenta = Q(cuenta__username__icontains=q)
            if not request.user.is_superuser:
                cuenta &= Q(cuenta__is_superuser=False)
            condicion = (Q(alias__icontains=q) | Q(nombre_equipo__icontains=q) | Q(cliente__nombre__icontains=q)
                         | Q(cliente__apellido__icontains=q) | cuenta)
            digitos = re.sub(r'[\s.-]', '', q)
            if digitos.isdecimal() and len(digitos) <= 9:
                condicion |= Q(codigo=int(digitos)) if len(digitos) == 9 else Q(codigo__startswith=digitos)
            lista = lista.filter(condicion)
        if filtro.cleaned_data['cliente']:
            lista = lista.filter(cliente=filtro.cleaned_data['cliente'])
        estado = filtro.cleaned_data['estado']
        limite = online_cutoff(timezone.now())
        if estado == 'en_linea':
            lista = lista.filter(ultima_senal__gte=limite)
        elif estado == 'sin_conexion':
            lista = lista.filter(Q(ultima_senal__lt=limite) | Q(ultima_senal__isnull=True))
        elif estado == 'sin_cliente':
            lista = lista.filter(cliente__isnull=True)
    elif filtro.is_bound:
        lista = lista.none()
    lista = lista.order_by('-ultima_senal', 'codigo')
    pagina = Paginator(lista, 50).get_page(request.GET.get('pagina'))
    return filtro, pagina


def _barras(filas, total, nombres=None):
    resultado = []
    for clave, cantidad in filas:
        etiqueta = (nombres or {}).get(clave, clave) or 'Sin informar'
        resultado.append({'etiqueta': etiqueta, 'cantidad': cantidad,
                          'porcentaje': round(cantidad * 100 / total) if total else 0})
    return resultado


def graficos(activos, contadores):
    """Datos para los gráficos del tablero (se dibujan con SVG y CSS, sin bibliotecas externas)."""
    total = contadores['registrados']
    en_linea = contadores['en_linea']
    circunferencia = 301.59  # 2 * pi * 48, radio del anillo en el SVG
    sistemas = activos.order_by().values_list('sistema').annotate(n=Count('pk')).order_by('-n')
    versiones = activos.order_by().values_list('version_kairos').annotate(n=Count('pk')).order_by('-n')[:5]
    clientes = (activos.order_by().values_list('cliente__numero', 'cliente__apellido', 'cliente__nombre').annotate(n=Count('pk')).order_by('-n')[:5])
    return {
        'porcentaje_en_linea': round(en_linea * 100 / total) if total else 0,
        'arco': round(circunferencia * en_linea / total, 2) if total else 0,
        'circunferencia': circunferencia,
        'sin_conexion': total - en_linea,
        'sistemas': _barras(sistemas, total, dict(Equipo.SISTEMAS)),
        'versiones': _barras(versiones, total),
        'clientes': _barras([(' '.join(filter(None, (last, first))) or 'Sin asignar', n)
                             for _, last, first, n in clientes], total),
    }


@section_required('equipos')
@sensitive_post_parameters('clave_usuario', 'clave_remoto')
def ficha(request, pk):
    equipo = get_object_or_404(alcance.equipos(request.user, Equipo.objects.select_related('cliente', 'cuenta', 'sesion_cuenta')), pk=pk)
    puede_editar = request.user.has_perm('dispositivos.change_equipo')
    if request.method == 'POST':
        if not puede_editar:
            raise PermissionDenied
        formulario = EquipoForm(request.POST, instance=equipo, editor=request.user)
        if formulario.is_valid():
            formulario.save()
            messages.success(request, 'Datos del equipo guardados.')
            return redirect('ficha', pk=equipo.pk)
    else:
        formulario = EquipoForm(instance=equipo, editor=request.user) if puede_editar else None
    return render(request, 'dispositivos/ficha.html', {
        'equipo': equipo, 'secretos': [('usuario', 'Contraseña de usuario', bool(equipo.usuario_cifrado)),
                                      ('remoto', 'Contraseña de acceso remoto', bool(equipo.remoto_cifrado))],
        'formulario': formulario, 'puede_editar': puede_editar,
        'puede_dar_baja': request.user.has_perm('dispositivos.dar_baja_equipo'), 'seccion': 'equipos',
        've_usuarios': 'gestor' in request.panel.visible,
        # Entrada 056: asistencias que se hicieron en este equipo (sesiones aceptadas), con la nota del técnico.
        'asistencias': _asistencias(request.user, equipo),
    })


def _asistencias(user, equipo):
    if not user.has_perm('relay.view_sesion'):
        return None
    from relay.models import Sesion
    return list(alcance.sesiones(user, Sesion.objects.filter(receptor=equipo, aceptada__isnull=False))
                .select_related('tecnico', 'tecnico__sesion_cuenta').order_by('-aceptada')[:30])


@section_required('equipos')
@permission_required('dispositivos.dar_baja_equipo', raise_exception=True)
@require_POST
def cambiar_baja(request, pk):
    equipo = get_object_or_404(alcance.equipos(request.user), pk=pk)
    if request.POST.get('confirmo') != 'si':
        messages.error(request, 'Marcá la confirmación para continuar.')
    elif equipo.baja is None:
        equipo.baja = timezone.now()
        equipo.save(update_fields=['baja'])
        messages.success(request, f'Equipo {equipo.codigo_formateado} dado de baja. Su ID queda reservado.')
    else:
        equipo.baja = None
        equipo.save(update_fields=['baja'])
        messages.success(request, f'Equipo {equipo.codigo_formateado} reactivado con el mismo ID.')
    return redirect('ficha', pk=equipo.pk)


@section_required('equipos')
@permission_required('dispositivos.ver_contrasenas', raise_exception=True)
@require_POST
@never_cache
@sensitive_variables()
def reveal(request, pk):
    key = request.POST.get('tipo')
    if key not in ('usuario', 'remoto'):
        return JsonResponse({'error': 'tipo_invalido'}, status=400)
    obj = get_object_or_404(alcance.equipos(request.user), pk=pk)
    token = getattr(obj, key + '_cifrado')
    if not token:
        return JsonResponse({'error': 'sin_contrasena'}, status=404)
    try:
        value = cipher().decrypt(bytes(token)).decode()
    except (InvalidToken, ValueError):
        return JsonResponse({'error': 'no_disponible'}, status=503)
    audit_password(request.user, obj, key)
    return JsonResponse({'clave': value})


def selected_ids(request, page):
    """Rechazar el lote entero si cambió de página o contiene IDs extraños o duplicados."""
    ids = request.POST.getlist('ids')
    visible = {str(item.pk): item.pk for item in page}
    if not ids or len(set(ids)) != len(ids) or not set(ids) <= visible.keys():
        messages.error(request, 'Selección vacía o inválida. Revisá el listado y volvé a seleccionar.')
        return []
    return [visible[value] for value in ids]


def _delete_equipment(request, rows):
    """La vista ya bloqueó los equipos en su transacción. El historial se borra junto al ID."""
    if request.POST.get('confirmo') != 'si':
        messages.error(request, 'Confirmá la eliminación para continuar.')
        return
    sessions, _ = Sesion.objects.filter(Q(tecnico__in=rows) | Q(receptor__in=rows)).delete()
    with connection.cursor() as cursor:
        cursor.execute("SET LOCAL kairos.eliminar_equipo = 'si'")
        count, _ = rows.delete()
        cursor.execute("SET LOCAL kairos.eliminar_equipo = 'no'")
    messages.success(request, f'Equipos eliminados · {count}. Sesiones eliminadas · {sessions}.')


@section_required('equipos')
@permission_required('dispositivos.delete_equipo', raise_exception=True)
@require_POST
@transaction.atomic
def equipment_delete(request, pk):
    rows = alcance.equipos(request.user).filter(pk=pk)
    get_object_or_404(rows.select_for_update().only('pk'))
    _delete_equipment(request, rows)
    return redirect('equipos')


@section_required('equipos')
@require_POST
@transaction.atomic
def equipment_action(request):
    action = request.POST.get('accion')
    permissions = {'asignar': 'change_equipo', 'agregar_cuenta': 'change_equipo',
                   'quitar_cuenta': 'change_equipo', 'desactivar': 'dar_baja_equipo',
                   'reactivar': 'dar_baja_equipo', 'eliminar': 'delete_equipo'}
    if action not in permissions or not request.user.has_perm('dispositivos.' + permissions[action]):
        raise PermissionDenied
    back = redirect('equipos')
    if request.GET:
        back['Location'] += '?' + request.GET.urlencode()
    _, page = equipment_page(request)
    ids = selected_ids(request, page)
    if not ids:
        return back
    # Bloquear cliente o cuenta antes de los equipos, igual que al desvincular por borrado.
    if action == 'asignar':
        value = request.POST.get('cliente')
        if value == '':
            client = None
        elif value and re.fullmatch('[1-9][0-9]{0,18}', value) and int(value) < 2**63:
            client = alcance.clientes(request.user).select_for_update().filter(pk=value).first()
            if not client:
                messages.error(request, 'El cliente ya no existe.')
                return back
        else:
            messages.error(request, 'Elegí un cliente válido o «Sin asignar».')
            return back
    elif action == 'agregar_cuenta':
        value = request.POST.get('cuenta', '')
        if not re.fullmatch('[1-9][0-9]{0,9}', value) or int(value) >= 2**31:
            messages.error(request, 'Elegí una cuenta válida.')
            return back
        account = active_accounts(request.user).select_for_update().filter(pk=value).first()
        if not account:
            messages.error(request, 'La cuenta no está disponible. Elegí una cuenta activa.')
            return back
    rows = Equipo.objects.filter(pk__in=ids)
    if len(list(rows.order_by('pk').select_for_update().values_list('pk', flat=True))) != len(ids):
        messages.error(request, 'Cambió el listado. Volvé a seleccionar los equipos.')
        return back
    if action == 'asignar':
        count = rows.update(cliente=client)
        result = 'Asignación actualizada'
    elif action in ('agregar_cuenta', 'quitar_cuenta'):
        count = rows.update(cuenta=account if action == 'agregar_cuenta' else None)
        result = 'Equipos agregados a la cuenta' if action == 'agregar_cuenta' else 'Equipos quitados de la cuenta'
    elif action == 'desactivar':
        count = rows.activos().update(baja=timezone.now())
        result = 'Equipos desactivados'
    elif action == 'reactivar':
        count = rows.filter(baja__isnull=False).update(baja=None)
        result = 'Equipos reactivados'
    else:
        _delete_equipment(request, rows)
        return back
    messages.success(request, f'{result} · {count}')
    return back
