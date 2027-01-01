"""Servicio de encuentro y retransmisión (relay) de Kairos Remote.

Cada app mantiene una conexión TLS 1.3 abierta con este servicio:
1. Se presenta con HELLO (token del equipo). Si el equipo existe y está activo, recibe WELCOME
   con su ID y queda "conectado". Debe enviar PING cada ping segundos; el servicio responde PING.
2. El técnico envía SESSION_REQUEST con el ID del otro equipo. El servicio reemplaza el nombre
   que mandó el técnico por su ID verificado y el nombre de su equipo, y reenvía la solicitud.
3. El equipo asistido responde SESSION_ACCEPT (con los permisos que concede) o SESSION_REJECT.
   Si no responde en espera_respuesta segundos, la solicitud vence.
4. Solo con la sesión aceptada y el permiso de ver, el servicio reenvía los VIDEO del equipo
   asistido al técnico. Cualquiera de los dos termina con CLOSE; un corte de red también.
5. Con el permiso de control, reenvía los INPUT del técnico al equipo asistido; con el de
   portapapeles, los CLIPBOARD en los dos sentidos (entrada 037).
6. Si ambos acuerdan FUNCION_FLUJO, reenvía VIDEO_ACK al equipo asistido y CURSOR al técnico.

HELLO habilita varias sesiones por conexión. Conocer un ID no da acceso: siempre decide
el equipo asistido, preguntando o comparando la prueba de la contraseña de acceso, que este
servicio reenvía sin registrarla. El historial queda en la tabla Sesion (basedatos.py).
"""
import asyncio
import collections
import logging
import ssl
import time

from asgiref.sync import sync_to_async
from django.utils import timezone

from . import basedatos
from . import protocolo as p
from .protocolo import Cierre, ErrorProtocolo, Rechazo, Tipo

log = logging.getLogger('kairos.relay')

MAX_SESIONES_POR_CONEXION = 16
MAX_CONTROL = 4096
MAX_ESPECIAL = {Tipo.SETTINGS: p.MAX_SETTINGS, Tipo.PRECHAT: p.MAX_PRECHAT,
                Tipo.CLIPBOARD: p.MAX_PORTAPAPELES + 64, Tipo.CHAT: p.MAX_CHAT + 64,
                Tipo.FILE: p.MAX_BLOQUE + 64, **dict.fromkeys(p.ESCRITORIO, p.MAX_ESCRITORIO)}
MAX_INPUT_POR_SEGUNDO = 400
MAX_FLUJO_POR_SEGUNDO = 240         # por sesión y por tipo (VIDEO_ACK y CURSOR)
LIMITE_COLA = 16 * 1024 * 1024      # pendiente de envío a partir del cual se corta la conexión
LIMITE_COLA_VIDEO = 768 * 1024      # si se supera, se descartan fotogramas hasta el próximo clave
LIMITE_COLA_CURSOR = 256 * 1024     # el próximo cursor reemplaza al descartado


def formatear(codigo: int) -> str:
    return f'{codigo // 1000000:03d} {codigo // 1000 % 1000:03d} {codigo % 1000:03d}'


class Conexion:
    def __init__(self, reader, writer, ip):
        self.reader = reader
        self.writer = writer
        self.ip = ip
        self.equipo = None      # basedatos.EquipoRelay tras un HELLO válido
        self.sesiones = set()
        self.multi = False
        self.prechat = False
        self.chats = set()
        self.verificado, self.verificado_hasta = False, 0.0  # 055: sesión del panel en la app (cacheada 60 s)
        self.solicitudes = collections.deque()
        self.marcas = collections.defaultdict(collections.deque)
        self.cerrada = False

    def ocupado(self):
        return len(self.sesiones) >= (MAX_SESIONES_POR_CONEXION if self.multi else 1)

    def pendiente(self) -> int:
        return self.writer.transport.get_write_buffer_size()

    def enviar(self, tipo, carga: bytes = b'') -> bool:
        if self.cerrada or self.writer.is_closing():
            return False
        if self.pendiente() > LIMITE_COLA:
            log.warning('conexion %s cortada: no recibe lo que se le envia', self.ip)
            self.cerrar()
            return False
        self.writer.write(p.trama(tipo, carga))
        return True

    def cerrar(self):
        if not self.cerrada:
            self.cerrada = True
            self.writer.close()


class SesionViva:
    def __init__(self, sesion: bytes, tecnico: Conexion, receptor: Conexion, pedidos: int,
                 funciones_pedidas: int = 0):
        self.id = sesion
        self.tecnico = tecnico
        self.receptor = receptor
        self.pedidos = pedidos
        self.concedidos = 0
        self.funciones_pedidas = funciones_pedidas
        self.funciones = 0
        self.activa = False
        self.terminada = False
        self.temporizador = None
        self.revision = self.monitores = 0
        self.marcas = collections.defaultdict(collections.deque)
        self.descartando = False
        self.archivos = {}  # destino -> cola de bloques y acuses demorados por el transporte

    def otro(self, conexion):
        return self.receptor if conexion is self.tecnico else self.tecnico


class Relay:
    def __init__(self, ping=20, espera_respuesta=60, espera_hello=10, solicitudes_por_minuto=10,
                 fallos_por_minuto_ip=20, max_conexiones=5000):
        self.ping = ping
        self.espera_respuesta = espera_respuesta
        self.espera_hello = espera_hello
        self.solicitudes_por_minuto = solicitudes_por_minuto
        self.fallos_por_minuto_ip = fallos_por_minuto_ip
        self.max_conexiones = max_conexiones
        self.conectados = {}   # ID público -> Conexion
        self.sesiones = {}     # identificador de 16 bytes -> SesionViva
        self.fallos = {}       # IP -> marcas de tiempo de presentaciones fallidas
        self.total = 0
        self.tareas = set()
        self.acepta_sesiones = True
        self.chats = {}
        self.openings = {}  # ID verificado -> intentos, incluso después de reconectar

    # ---- utilidades ---------------------------------------------------------------

    async def _bd(self, funcion, *args):
        # Un solo hilo para el ORM: las escrituras se aplican en el orden en que se piden.
        return await sync_to_async(funcion, thread_sensitive=True)(*args)

    def _ventana(self, marcas: collections.deque, limite: int, segundos: int = 60) -> bool:
        """Registra un intento salvo que ya se haya alcanzado el límite en la ventana."""
        ahora = time.monotonic()
        while marcas and ahora - marcas[0] >= segundos:
            marcas.popleft()
        if len(marcas) >= limite:
            return False
        marcas.append(ahora)
        return True

    def _ip_bloqueada(self, ip) -> bool:
        marcas = self.fallos.get(ip)
        if not marcas:
            return False
        ahora = time.monotonic()
        while marcas and ahora - marcas[0] > 60:
            marcas.popleft()
        if not marcas:
            del self.fallos[ip]
            return False
        return len(marcas) >= self.fallos_por_minuto_ip

    def _fallo(self, ip):
        self.fallos.setdefault(ip, collections.deque()).append(time.monotonic())

    async def _leer(self, c: Conexion, espera: float):
        cabecera = await asyncio.wait_for(c.reader.readexactly(p.CABECERA), espera)
        tipo, longitud = p.leer_cabecera(cabecera)
        maximo = MAX_ESPECIAL.get(tipo, MAX_CONTROL)
        if tipo != Tipo.VIDEO and longitud > maximo:
            raise ErrorProtocolo('trama de control demasiado grande')
        if (tipo == Tipo.VIDEO or tipo in MAX_ESPECIAL) and c.equipo is None:
            raise ErrorProtocolo('trama grande antes de presentarse')
        carga = await asyncio.wait_for(c.reader.readexactly(longitud), espera) if longitud else b''
        return tipo, carga

    # ---- conexión ---------------------------------------------------------------------

    async def atender(self, reader, writer):
        nombre = writer.get_extra_info('peername')
        c = Conexion(reader, writer, nombre[0] if nombre else None)
        if self.total >= self.max_conexiones or self._ip_bloqueada(c.ip):
            writer.close()
            return
        self.total += 1
        try:
            if await self._presentacion(c):
                await self._bucle(c)
        except ErrorProtocolo as error:
            log.info('conexion %s cortada: %s', c.ip, error)
            if c.equipo is None:
                self._fallo(c.ip)
        except (asyncio.IncompleteReadError, asyncio.TimeoutError, ConnectionError, OSError, ssl.SSLError):
            pass
        finally:
            self.total -= 1
            c.cerrar()
            await self._desconectar(c)

    async def _presentacion(self, c: Conexion) -> bool:
        tipo, carga = await self._leer(c, self.espera_hello)
        if tipo != Tipo.HELLO:
            raise ErrorProtocolo('se esperaba HELLO')
        version, token, _, capacidades = p.leer_hello(carga)
        c.prechat = bool(capacidades & p.KR_CAP_PRECHAT)
        c.multi = bool(capacidades & p.KR_CAP_MULTI_SESSION)
        if version != p.VERSION:
            raise ErrorProtocolo('versión del protocolo no soportada')
        equipo = await self._bd(basedatos.autenticar, token)
        if equipo is None:
            log.info('presentacion rechazada desde %s (equipo desconocido o de baja)', c.ip)
            self._fallo(c.ip)
            return False
        anterior = self.conectados.get(equipo.codigo)
        while anterior is not None:
            log.info('%s se volvio a conectar: se cierra la conexion anterior', formatear(equipo.codigo))
            anterior.cerrar()
            await self._desconectar(anterior)
            anterior = self.conectados.get(equipo.codigo)
        c.equipo = equipo
        self.conectados[equipo.codigo] = c
        c.enviar(Tipo.WELCOME, p.welcome(equipo.codigo, self.ping))
        await self._bd(basedatos.marcar_conexion, equipo.id, c.ip)
        log.info('%s conectado desde %s', formatear(equipo.codigo), c.ip)
        return True

    async def _bucle(self, c: Conexion):
        manejadores = {
            Tipo.SESSION_REQUEST: self._solicitud,
            Tipo.SESSION_ACCEPT: self._aceptacion,
            Tipo.SESSION_REJECT: self._rechazo,
            Tipo.CLOSE: self._cierre,
        }
        while not c.cerrada:
            tipo, carga = await self._leer(c, self.ping * 3)
            if c.cerrada:
                return
            if tipo == Tipo.PING:
                if carga:
                    raise ErrorProtocolo('PING con carga')
                c.enviar(Tipo.PING)
            elif tipo == Tipo.VIDEO:
                self._video(c, carga)
            elif tipo in (Tipo.VIDEO_ACK, Tipo.CURSOR):
                self._flujo(c, tipo, carga)
            elif tipo == Tipo.INPUT:
                self._input(c, carga)
            elif tipo == Tipo.CLIPBOARD:
                self._portapapeles(c, carga)
            elif tipo in (Tipo.CHAT, Tipo.FILE):
                self._herramientas(c, tipo, carga)
            elif tipo == Tipo.PRECHAT:
                await self._prechat(c, carga)
            elif tipo == Tipo.SETTINGS:
                self._settings(c, carga)
            elif tipo in p.ESCRITORIO:
                self._escritorio(c, tipo, carga)
            elif tipo in manejadores:
                await manejadores[tipo](c, carga)
            else:
                raise ErrorProtocolo('trama no permitida después de la presentación')

    async def _desconectar(self, c: Conexion):
        # Iniciar todos los cierres aun si una escritura del historial falla.
        tareas = []
        if c.equipo is not None and self.conectados.get(c.equipo.codigo) is c:
            del self.conectados[c.equipo.codigo]
            log.info('%s desconectado', formatear(c.equipo.codigo))
            tareas.append(self._bd(basedatos.marcar_conexion, c.equipo.id, None))
        for cid in list(c.chats):
            self._close_chat(cid, c)
        tareas.extend(self._cortar(c, sv) for sv in c.sesiones)
        if tareas:
            await asyncio.gather(*tareas)

    async def _cortar(self, c, sv):
        if sv.terminada:
            return
        if c is sv.tecnico:
            await self._terminar(sv, 'cortada' if sv.activa else 'cancelada', 'tecnico',
                                 receptor=(Tipo.CLOSE, p.cierre(sv.id, Cierre.ERROR)))
        elif sv.activa:
            await self._terminar(sv, 'cortada', 'receptor', tecnico=(Tipo.CLOSE, p.cierre(sv.id, Cierre.ERROR)))
        else:
            await self._terminar(sv, 'cortada', 'receptor',
                                 tecnico=(Tipo.SESSION_REJECT, p.rechazo(sv.id, Rechazo.NO_CONECTADO)))

    # ---- sesiones ---------------------------------------------------------------------

    def _liberar(self, sv: SesionViva):
        sv.terminada = True
        for _, tarea in sv.archivos.values():
            tarea.cancel()
        sv.archivos.clear()
        if sv.temporizador is not None:
            sv.temporizador.cancel()
        if self.sesiones.get(sv.id) is sv:
            del self.sesiones[sv.id]
        for conexion in (sv.tecnico, sv.receptor):
            conexion.sesiones.discard(sv)

    async def _terminar(self, sv: SesionViva, estado: str, fin_por: str, tecnico=None, receptor=None):
        if sv.terminada:
            return
        self._liberar(sv)
        if tecnico:
            sv.tecnico.enviar(*tecnico)
        if receptor:
            sv.receptor.enviar(*receptor)
        log.info('sesion %s: %s (%s)', sv.id.hex()[:8], estado, fin_por)
        await self._bd(basedatos.terminar_sesion, sv.id, estado, fin_por)

    async def _solicitud(self, c: Conexion, carga: bytes):
        sesion, destino, permisos, _, prueba, funciones = p.leer_solicitud(carga)
        rechazar = lambda motivo: c.enviar(Tipo.SESSION_REJECT, p.rechazo(sesion, motivo))  # noqa: E731
        if not self._ventana(c.solicitudes, self.solicitudes_por_minuto):
            rechazar(Rechazo.SIN_MOTIVO)
            return
        if sesion in self.sesiones:
            rechazar(Rechazo.OCUPADO)
            return
        if c.ocupado():
            receptor = self.conectados.get(destino)
            if receptor is not None and receptor is not c:
                await self._bd(basedatos.crear_sesion, sesion, c.equipo.id, receptor.equipo.id, destino, permisos,
                               'ocupado', c.ip, receptor.ip)
            rechazar(Rechazo.OCUPADO)
            return
        if destino == c.equipo.codigo:
            rechazar(Rechazo.SIN_MOTIVO)
            return
        if not self.acepta_sesiones:  # apagado desde el Gestor de IDs
            rechazar(Rechazo.BLOQUEADO)
            return
        receptor = self.conectados.get(destino)
        if receptor is None or receptor.ocupado() or any(
                sv.tecnico is c and sv.receptor is receptor for sv in c.sesiones):
            # No se distingue "no existe" de "no está conectado": el ID no revela nada.
            equipo = receptor.equipo if receptor else await self._bd(basedatos.buscar_codigo, destino)
            estado = 'ocupado' if receptor else 'no_disponible'
            if equipo is not None:
                await self._bd(basedatos.crear_sesion, sesion, c.equipo.id, equipo.id, destino, permisos, estado,
                               c.ip, receptor.ip if receptor else None)
            rechazar(Rechazo.OCUPADO if receptor else Rechazo.NO_CONECTADO)
            return

        sv = SesionViva(sesion, c, receptor, permisos, funciones)
        self.sesiones[sesion] = sv
        c.sesiones.add(sv)
        receptor.sesiones.add(sv)
        creada = await self._bd(basedatos.crear_sesion, sesion, c.equipo.id, receptor.equipo.id, destino, permisos,
                                'solicitada', c.ip, receptor.ip, bool(prueba))
        if not creada:  # identificador repetido: nunca se pisa una sesión existente
            self._liberar(sv)
            rechazar(Rechazo.SIN_MOTIVO)
            return
        if sv.terminada:  # alguno se desconectó mientras se guardaba
            return
        nombre = f'{formatear(c.equipo.codigo)} · {c.equipo.nombre}'
        extra = {}
        if receptor.prechat:  # 055: nombre para el chat y marca de verificado, solo a Windows 0.8.2 o posterior
            extra = dict(nombre_chat=p.leer_nombre_chat(carga) or p.nombre_visible(c.equipo.nombre),
                         verificado=await self._verificado(c))
            if sv.terminada:
                return
        receptor.enviar(Tipo.SESSION_REQUEST, p.solicitud(sesion, destino, permisos, nombre, prueba, funciones,
                                                          **extra))
        sv.temporizador = asyncio.get_running_loop().call_later(self.espera_respuesta, self._programar_vencimiento, sv)
        log.info('sesion %s: %s pide asistir a %s%s', sesion.hex()[:8], formatear(c.equipo.codigo), formatear(destino),
                 ' (con contraseña)' if prueba else '')

    def _programar_vencimiento(self, sv: SesionViva):
        tarea = asyncio.ensure_future(self._vencer(sv))
        self.tareas.add(tarea)
        tarea.add_done_callback(self.tareas.discard)

    async def _vencer(self, sv: SesionViva):
        if sv.terminada or sv.activa:
            return
        await self._terminar(sv, 'sin_respuesta', 'servidor',
                             tecnico=(Tipo.SESSION_REJECT, p.rechazo(sv.id, Rechazo.SIN_RESPUESTA)),
                             receptor=(Tipo.CLOSE, p.cierre(sv.id, Cierre.SIN_MOTIVO)))

    def _sesion_de(self, c: Conexion, sesion: bytes):
        sv = self.sesiones.get(sesion)
        if sv is None or sv.terminada or c not in (sv.tecnico, sv.receptor):
            return None  # mensaje tardío de una sesión que ya terminó, o ajena: se ignora
        return sv

    async def _aceptacion(self, c: Conexion, carga: bytes):
        sesion, permisos, plataforma, funciones = p.leer_aceptacion(carga)
        sv = self._sesion_de(c, sesion)
        if sv is None or c is not sv.receptor or sv.activa:
            return
        concedidos = permisos & sv.pedidos
        if not concedidos & p.PERM_VER:
            await self._terminar(sv, 'rechazada', 'receptor',
                                 tecnico=(Tipo.SESSION_REJECT, p.rechazo(sesion, Rechazo.RECHAZADA)))
            return
        sv.activa = True
        sv.funciones = sv.funciones_pedidas & funciones
        if not sv.funciones & p.FUNCION_ARCHIVOS:
            concedidos &= ~p.PERM_ARCHIVOS
        sv.concedidos = concedidos
        if sv.temporizador is not None:
            sv.temporizador.cancel()
        # Solo después del consentimiento. Nunca usar un nombre provisto en la trama.
        nombre = ''
        if sv.tecnico.multi and c.equipo.nombre != 'Sin nombre':
            nombre = ''.join(ch for ch in c.equipo.nombre if ch.isprintable()).strip()
        sv.tecnico.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sesion, concedidos, plataforma, sv.funciones, nombre))
        log.info('sesion %s: aceptada%s', sesion.hex()[:8], ' (Android)' if plataforma == p.Plataforma.ANDROID else '')
        await self._bd(basedatos.aceptar_sesion, sesion, concedidos)

    async def _rechazo(self, c: Conexion, carga: bytes):
        sesion, motivo = p.leer_rechazo(carga)
        sv = self._sesion_de(c, sesion)
        if sv is None or c is not sv.receptor or sv.activa:
            return
        if motivo not in (Rechazo.RECHAZADA, Rechazo.BLOQUEADO, Rechazo.CLAVE_INCORRECTA):
            motivo = Rechazo.RECHAZADA
        await self._terminar(sv, 'rechazada', 'receptor', tecnico=(Tipo.SESSION_REJECT, p.rechazo(sesion, motivo)))

    async def _cierre(self, c: Conexion, carga: bytes):
        sesion, motivo = p.leer_cierre(carga)
        sv = self._sesion_de(c, sesion)
        if sv is None:
            return
        motivo = motivo or Cierre.USUARIO
        if c is sv.tecnico:
            estado = 'finalizada' if sv.activa else 'cancelada'
            await self._terminar(sv, estado, 'tecnico', receptor=(Tipo.CLOSE, p.cierre(sesion, motivo)))
        elif sv.activa:
            await self._terminar(sv, 'finalizada', 'receptor', tecnico=(Tipo.CLOSE, p.cierre(sesion, motivo)))
        else:
            await self._terminar(sv, 'rechazada', 'receptor',
                                 tecnico=(Tipo.SESSION_REJECT, p.rechazo(sesion, Rechazo.RECHAZADA)))

    def _limitar(self, c, sv, grupo, limite):
        # El total incluye tramas tardías o ajenas. No crear contadores por ID no verificado.
        if not self._ventana(c.marcas[grupo], limite * (4 if c.multi else 1), 1) or (
                sv and not self._ventana(sv.marcas[c, grupo], limite, 1)):
            raise ErrorProtocolo(f'demasiadas tramas de {grupo}')

    def _escritorio(self, c, tipo, carga):
        sesion, op, indice, revision, cantidad = p.leer_escritorio(tipo, carga)
        sv = self._sesion_de(c, sesion)
        self._limitar(c, sv, 'escritorio', 30)
        if not sv or not sv.activa or not sv.concedidos & p.PERM_VER or not sv.funciones & p.ESCRITORIO[tipo]:
            return
        if (c is sv.tecnico) != (op in (2, 3, 4, 5, 10, 11)):
            return
        if tipo == Tipo.MONITORS:
            if op == 1:
                sv.revision, sv.monitores = revision, cantidad
            elif revision != sv.revision or indice > sv.monitores:
                return
        elif not sv.concedidos & p.PERM_CONTROL:
            return
        sv.otro(c).enviar(tipo, carga)

    def _settings(self, c, data):
        sid, op, pairs, name, detail = p.leer_settings(data)
        sv = self._sesion_de(c, sid)
        self._limitar(c, sv, 'ajustes', 10)
        if (sv and sv.activa and sv.funciones & p.FEATURE_SETTINGS and sv.concedidos & p.PERM_VER
                and sv.concedidos & p.PERM_CONTROL and (c is sv.tecnico) == (op in p.DEL_TECNICO)):
            # Reemitir solo los campos que se validaron.
            sv.otro(c).enviar(Tipo.SETTINGS, p.codificar((1, sid), (2, op), (3, pairs), (4, name), (5, detail)))
            # Historial del panel: qué ajustes pidió cambiar el técnico, nunca los valores ni la contraseña.
            if op in (p.APPLY, p.ACCESS):
                claves = [8] if op == p.ACCESS else sorted(set(pairs[::2]))
                cambio = {'hora': timezone.localtime().isoformat(timespec='seconds'),
                          'ajustes': [p.AJUSTES.get(k, str(k)) for k in claves]}
                if op == p.ACCESS:
                    cambio['ajustes'] = ['contraseña de acceso (quitada)' if not detail else 'contraseña de acceso']
                tarea = asyncio.ensure_future(self._bd(basedatos.registrar_ajustes, sid, cambio))
                self.tareas.add(tarea)
                tarea.add_done_callback(self.tareas.discard)

    def _close_chat(self, cid, sender=None):
        entry = self.chats.pop(cid, None)
        if entry:
            a, b, _, timer = entry
            timer.cancel()
            for peer, other in ((a, b), (b, a)):
                peer.chats.discard(cid)
                if peer is not sender:
                    peer.enviar(Tipo.PRECHAT, p.prechat(cid, p.CLOSE_CHAT, other.equipo.codigo))

    def _forget_openings(self, code):
        marks = self.openings[code]
        remaining = 3600 + marks[-1] - time.monotonic()
        if remaining > 0:
            asyncio.get_running_loop().call_later(remaining, self._forget_openings, code)
        else:
            del self.openings[code]

    async def _verificado(self, c) -> bool:
        """055: el emisor tiene iniciada en la app la sesión de un usuario activo del panel (personal propio).
        Solo así el chat muestra la marca de verificado; el nombre lo elige cada equipo en Ajustes."""
        ahora = time.monotonic()
        if ahora >= c.verificado_hasta:
            c.verificado = await self._bd(basedatos.verificado, c.equipo.id)
            c.verificado_hasta = ahora + 60
        return c.verificado

    async def _prechat(self, c, data):
        if not c.prechat:
            return
        cid, op, code, text, propio = p.leer_prechat(data)
        if not self._ventana(c.marcas['prechat'], 120):
            return
        origin = c.equipo.codigo
        peer = self.conectados.get(code)

        def reject(reason=p.UNAVAILABLE):
            c.enviar(Tipo.PRECHAT, p.prechat(cid, reason, code))

        if op == p.OPEN:
            marks = self.openings.setdefault(origin, collections.deque())
            if not marks:
                asyncio.get_running_loop().call_later(3600, self._forget_openings, origin)
            now = time.monotonic()
            if sum(now - stamp < 60 for stamp in marks) >= 5 or not self._ventana(marks, 30, 3600):
                return reject(p.THROTTLED)
            if (not peer or not peer.prechat or peer is c or peer.cerrada or cid in self.chats
                    or len(peer.chats) >= 32 or len(c.chats) >= 32
                    or any(self.chats[key][:2] == (c, peer) for key in c.chats)):
                return reject()
            timer = asyncio.get_running_loop().call_later(86400, self._close_chat, cid)
            self.chats[cid] = c, peer, collections.deque(), timer
            c.chats.add(cid)
            peer.chats.add(cid)
        entry = self.chats.get(cid)
        if not entry or not ((entry[0] is c and entry[1] is peer) or (entry[1] is c and entry[0] is peer)):
            return reject()
        if op == p.CLOSE_CHAT:
            return self._close_chat(cid, c)
        if op == p.READ and c is entry[0]:
            return
        if op != p.READ and not self._ventana(entry[2], 30):
            return reject(p.THROTTLED)
        name = p.nombre_visible(propio) or p.nombre_visible(c.equipo.nombre)
        verified = op in (p.OPEN, p.MESSAGE) and await self._verificado(c)
        if c.cerrada or self.chats.get(cid) is not entry:
            return
        if not peer.enviar(Tipo.PRECHAT, p.prechat(cid, op, origin, text, name, verified)):
            self._close_chat(cid, peer)
        elif op == p.OPEN:
            # 056: «Entregado». Al técnico verificado se le dice si el destino tiene contraseña de acceso, así
            # «Conectar» la pide o espera a que el cliente acepte.
            acceso = await self._bd(basedatos.acceso_configurado, peer.equipo.id) if verified else None
            estado = 0 if acceso is None else 2 if acceso else 1
            c.enviar(Tipo.PRECHAT, p.prechat(cid, p.DELIVERED, code, access=estado))

    def _herramientas(self, c, tipo, carga):
        chat = tipo == Tipo.CHAT
        sesion, technician, op = (p.leer_chat(carga)[0], None, 0) if chat else p.leer_archivo(carga)
        sv = self._sesion_de(c, sesion)
        if not sv or not sv.activa or not sv.concedidos & p.PERM_VER:
            return
        if chat:
            if not sv.funciones & p.FUNCION_CHAT:
                return
        elif not (sv.funciones & p.FUNCION_ARCHIVOS and sv.concedidos & p.PERM_ARCHIVOS):
            return
        elif technician is not None and (not sv.funciones & p.FUNCION_GESTOR or technician != (c is sv.tecnico)):
            return
        elif op >= 21 and not sv.funciones & p.FEATURE_CLIPFILES:
            return
        destino = sv.otro(c)
        if chat or (destino not in sv.archivos and destino.pendiente() + len(carga) + p.CABECERA <= LIMITE_COLA_VIDEO):
            destino.enviar(tipo, carga)
            return
        # Nunca detener la lectura del video, INPUT o PING detrás de un archivo.
        # Con un bloque por sentido pueden cruzarse también su acuse y una cancelación.
        if destino not in sv.archivos:
            cola = collections.deque()
            tarea = asyncio.create_task(self._vaciar_archivos(sv, destino, cola))
            self.tareas.add(tarea)
            tarea.add_done_callback(self.tareas.discard)
            sv.archivos[destino] = cola, tarea
        cola, _ = sv.archivos[destino]
        if len(cola) >= 4:
            raise ErrorProtocolo('demasiados bloques pendientes')
        cola.append(carga)

    async def _vaciar_archivos(self, sv, destino, cola):
        try:
            while cola and not sv.terminada and sv in destino.sesiones:
                if destino.pendiente() + len(cola[0]) + p.CABECERA <= LIMITE_COLA_VIDEO:
                    if not destino.enviar(Tipo.FILE, cola.popleft()):
                        return
                else:
                    await asyncio.wait_for(destino.writer.drain(), 5)
                    await asyncio.sleep(0.01)
        except (ConnectionError, asyncio.TimeoutError, OSError):
            pass  # sin acuse, la app cancela la transferencia
        finally:
            sv.archivos.pop(destino, None)

    def _video(self, c: Conexion, carga: bytes):
        sesion, clave = p.leer_video(carga)
        sv = self._sesion_de(c, sesion)
        if sv is None or not sv.activa or c is not sv.receptor or not sv.concedidos & p.PERM_VER:
            return
        tecnico = sv.tecnico
        if tecnico.pendiente() > LIMITE_COLA_VIDEO:
            sv.descartando = True  # el técnico no da abasto: se espera al próximo fotograma clave
            return
        if sv.descartando and not clave:
            return
        sv.descartando = False
        tecnico.enviar(Tipo.VIDEO, carga)

    def _flujo(self, c: Conexion, tipo: Tipo, carga: bytes):
        sesion = p.leer_video_ack(carga)[0] if tipo == Tipo.VIDEO_ACK else p.leer_cursor(carga)[0]
        sv = self._sesion_de(c, sesion)
        self._limitar(c, sv, tipo, MAX_FLUJO_POR_SEGUNDO)
        # Las apps 0.4.x se desconectan si reciben un tipo de trama desconocido.
        if sv is None or not sv.activa or not sv.concedidos & p.PERM_VER or not sv.funciones & p.FUNCION_FLUJO:
            return
        if tipo == Tipo.VIDEO_ACK:
            if c is sv.tecnico:
                sv.receptor.enviar(tipo, carga)
        elif c is sv.receptor and sv.tecnico.pendiente() <= LIMITE_COLA_CURSOR:
            sv.tecnico.enviar(tipo, carga)

    def _input(self, c: Conexion, carga: bytes):
        sesion, _ = p.leer_input(carga)
        sv = self._sesion_de(c, sesion)
        self._limitar(c, sv, Tipo.INPUT, MAX_INPUT_POR_SEGUNDO)
        if sv is None or not sv.activa or c is not sv.tecnico or not sv.concedidos & p.PERM_CONTROL:
            return
        sv.receptor.enviar(Tipo.INPUT, carga)

    def _portapapeles(self, c: Conexion, carga: bytes):
        sesion, _ = p.leer_portapapeles(carga)
        sv = self._sesion_de(c, sesion)
        if sv is None or not sv.activa or not sv.concedidos & p.PERM_PORTAPAPELES:
            return
        sv.otro(c).enviar(Tipo.CLIPBOARD, carga)


    def aplicar(self, config):
        """Configuración del panel (ServerConfig): rige para las solicitudes nuevas."""
        self.espera_respuesta = config.espera_respuesta
        self.solicitudes_por_minuto = config.solicitudes_minuto
        self.acepta_sesiones = config.acepta_sesiones


async def senal_periodica(relay: Relay, cada=30):
    inicio = timezone.now()
    while True:
        try:
            relay.aplicar(await sync_to_async(basedatos.senal_relay, thread_sensitive=True)(inicio))
        except Exception:  # la base puede estar caída un momento: el relay sigue atendiendo
            log.exception('no se pudo leer la configuracion del relay')
        await asyncio.sleep(cada)


def contexto_tls(certificado: str, clave: str) -> ssl.SSLContext:
    """Solo TLS 1.3, como exige la app."""
    contexto = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    contexto.minimum_version = ssl.TLSVersion.TLSv1_3
    contexto.load_cert_chain(certificado, clave)
    return contexto


async def servir(relay: Relay, host: str, puerto: int, contexto=None, listo=None):
    cerradas = await sync_to_async(basedatos.cerrar_abiertas, thread_sensitive=True)()
    if cerradas:
        log.info('%d sesiones que habian quedado abiertas se marcaron como cortadas', cerradas)
    servidor = await asyncio.start_server(relay.atender, host, puerto, ssl=contexto,
                                          ssl_handshake_timeout=10 if contexto else None)
    direcciones = ', '.join(str(s.getsockname()[:2]) for s in servidor.sockets)
    log.info('relay escuchando en %s (%s)', direcciones, 'TLS 1.3' if contexto else 'sin cifrar, solo pruebas')
    if listo is not None:
        listo(servidor)
    senal = asyncio.ensure_future(senal_periodica(relay))
    try:
        async with servidor:
            await servidor.serve_forever()
    finally:
        senal.cancel()
