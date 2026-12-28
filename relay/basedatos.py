"""Acceso a la base desde el relay. Funciones síncronas del ORM de Django: servidor.py las
llama con sync_to_async (un solo hilo, en orden), nunca dentro del ciclo de asyncio."""
import uuid
from dataclasses import dataclass

from django.db import IntegrityError, close_old_connections, connection, transaction
from django.utils import timezone

from dispositivos.models import Equipo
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


def buscar_codigo(codigo: int):
    """Equipo activo con ese ID público, o None."""
    _renovar()
    e = Equipo.objects.filter(codigo=codigo, baja__isnull=True).first()
    return _equipo(e) if e else None


def crear_sesion(sesion: bytes, tecnico_id, receptor_id, codigo_destino: int, permisos: int, estado: str,
                 ip_tecnico, ip_receptor=None) -> bool:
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
                ip_tecnico=ip_tecnico, ip_receptor=ip_receptor)
    except IntegrityError:
        return False
    return True


def aceptar_sesion(sesion: bytes, permisos: int):
    _renovar()
    Sesion.objects.filter(id=uuid.UUID(bytes=sesion), estado='solicitada').update(
        estado='activa', aceptada=timezone.now(), permisos_concedidos=permisos)


def terminar_sesion(sesion: bytes, estado: str, fin_por: str):
    """Cierra la sesión si sigue abierta. Un segundo aviso de fin no cambia nada."""
    _renovar()
    Sesion.objects.filter(id=uuid.UUID(bytes=sesion), estado__in=('solicitada', 'activa')).update(
        estado=estado, finalizada=timezone.now(), fin_por=fin_por)


def cerrar_abiertas():
    """Al arrancar el relay no hay ninguna conexión: lo que quedó abierto se cortó."""
    _renovar()
    return Sesion.objects.filter(estado__in=('solicitada', 'activa')).update(
        estado='cortada', finalizada=timezone.now(), fin_por='servidor')
