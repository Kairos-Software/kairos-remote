"""Acceso a la base desde el relay. Funciones síncronas del ORM de Django: servidor.py las
llama con sync_to_async (un solo hilo, en orden), nunca dentro del ciclo de asyncio."""
import uuid
from dataclasses import dataclass

from django.db import IntegrityError, close_old_connections, connection, transaction
from django.utils import timezone

from dispositivos.models import Equipo, ServerConfig
from dispositivos.servicios import hash_token

from .models import Sesion


def _renovar():
    # Descarta una conexión vencida o caída (el relay corre días sin reiniciarse). Dentro de una
    # transacción (las pruebas) no se toca.
    if not connection.in_atomic_block:
        close_old_connections()


@dataclass(frozen=True)
class EquipoRelay:
    id: uuid.UUID
    codigo: int
    nombre: str


def _equipo(e):
    return EquipoRelay(e.id, e.codigo, e.alias or e.nombre_equipo or 'Sin nombre')


def autenticar(token: bytes):
    """Equipo activo dueño del token, o None (token desconocido o equipo dado de baja)."""
    _renovar()
    e = Equipo.objects.filter(token_hash=hash_token(token), baja__isnull=True).first()
    return _equipo(e) if e else None


def verificado(equipo_id) -> bool:
    """Entrada 055: la app de ese equipo tiene iniciada la sesión de un usuario activo del panel."""
    _renovar()
    return Equipo.objects.filter(pk=equipo_id, baja__isnull=True, sesion_cuenta__is_active=True).exists()


def acceso_configurado(equipo_id):
    """Entrada 056: lo que informó el equipo en su última señal (None si no lo informa)."""
    _renovar()
    return Equipo.objects.filter(pk=equipo_id).values_list('acceso_configurado', flat=True).first()


def buscar_codigo(codigo: int):
    """Equipo activo con ese ID público, o None."""
    _renovar()
    e = Equipo.objects.filter(codigo=codigo, baja__isnull=True).first()
    return _equipo(e) if e else None


def crear_sesion(sesion: bytes, tecnico_id, receptor_id, codigo_destino: int, permisos: int, estado: str,
                 ip_tecnico, ip_receptor=None, con_contrasena=False) -> bool:
    """False si ya existe una sesión con ese identificador (reintento o identificador repetido)."""
    _renovar()
    ahora = timezone.now()
    terminal = estado not in ('solicitada', 'activa')
    try:
        with transaction.atomic():
            Sesion.objects.create(
                id=uuid.UUID(bytes=sesion), tecnico_id=tecnico_id, receptor_id=receptor_id,
                codigo_destino=codigo_destino, permisos_pedidos=permisos, estado=estado, solicitada=ahora,
                finalizada=ahora if terminal else None, fin_por='servidor' if terminal else '',
                ip_tecnico=ip_tecnico, ip_receptor=ip_receptor, con_contrasena=con_contrasena)
    except IntegrityError:
        return False
    return True


def aceptar_sesion(sesion: bytes, permisos: int):
    _renovar()
    Sesion.objects.filter(id=uuid.UUID(bytes=sesion), estado='solicitada').update(
        estado='activa', aceptada=timezone.now(), permisos_concedidos=permisos)


def registrar_ajustes(sesion: bytes, cambio: dict):
    """Entrada 055: ajustes que el técnico cambió desde la sesión (sin valores). Hasta 50 por sesión."""
    _renovar()
    with transaction.atomic():
        fila = Sesion.objects.select_for_update().filter(id=uuid.UUID(bytes=sesion)).only('ajustes_remotos').first()
        if fila is not None and len(fila.ajustes_remotos) < 50:
            fila.ajustes_remotos.append(cambio)
            fila.save(update_fields=['ajustes_remotos'])


def terminar_sesion(sesion: bytes, estado: str, fin_por: str):
    """Cierra la sesión si sigue abierta. Un segundo aviso de fin no cambia nada."""
    _renovar()
    Sesion.objects.filter(id=uuid.UUID(bytes=sesion), estado__in=('solicitada', 'activa')).update(
        estado=estado, finalizada=timezone.now(), fin_por=fin_por)


def cerrar_abiertas():
    """Al arrancar el relay no hay ninguna conexión: lo que quedó abierto se cortó."""
    _renovar()
    Equipo.objects.filter(relay_conectado__isnull=False).update(relay_conectado=None, relay_ip=None)
    return Sesion.objects.filter(estado__in=('solicitada', 'activa')).update(
        estado='cortada', finalizada=timezone.now(), fin_por='servidor')


def marcar_conexion(equipo_id, ip):
    """ip None = se desconectó. Lo muestra el Gestor de IDs."""
    _renovar()
    Equipo.objects.filter(pk=equipo_id).update(relay_conectado=timezone.now() if ip else None, relay_ip=ip)


@dataclass(frozen=True)
class ConfigRelay:
    espera_respuesta: int = 60
    solicitudes_minuto: int = 10
    acepta_sesiones: bool = True


def senal_relay(inicio):
    """Señal de vida del relay (cada 30 s) y su configuración vigente, editable en el panel."""
    _renovar()
    config, _ = ServerConfig.objects.get_or_create(pk=1)
    ServerConfig.objects.filter(pk=1).update(relay_inicio=inicio, relay_senal=timezone.now())
    return ConfigRelay(config.relay_espera_respuesta, config.relay_solicitudes_minuto, config.relay_acepta_sesiones)
