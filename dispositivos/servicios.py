"""Reglas de negocio de los dispositivos, sin HTTP: alta, señal y límites.

Equivale al registro central de laboratorio (archivo/registro_laboratorio/Central/registry.mjs) llevado a Django,
con las mismas garantías: alta idempotente, ID atómico y único con reintento de colisiones y
bajas reversibles que conservan el número.
"""
import hashlib
import secrets
import time

from django.db import IntegrityError, connection, transaction
from django.utils import timezone

from .models import Equipo, online_cutoff

# Códigos de ejemplo que muestra la demo de diseño: nunca se asignan a un equipo real.
CODIGOS_EXCLUIDOS = frozenset({563192748, 842593271, 273186429})
INTENTOS_CODIGO = 64
CAMPOS_TECNICOS = ('nombre_equipo', 'sistema', 'version_sistema', 'arquitectura', 'version_kairos', 'procesador', 'memoria',
                   'fabricante', 'modelo', 'usuario_actual', 'usuarios', 'discos', 'bateria', 'cargando',
                   'numero_serie', 'numero_parte', 'office', 'inicio_automatico', 'acceso_configurado')


class EquipoDadoDeBaja(Exception):
    pass


class SinCodigoDisponible(Exception):
    pass


def hash_token(token: bytes) -> bytes:
    return hashlib.sha256(token).digest()


def generar_codigo() -> int:
    while True:
        codigo = 100_000_000 + secrets.randbelow(900_000_000)
        if codigo not in CODIGOS_EXCLUIDOS:
            return codigo


def _aplicar_inventario(equipo, inventario):
    cambios = []
    for campo in CAMPOS_TECNICOS:
        if campo in inventario and getattr(equipo, campo) != inventario[campo]:
            setattr(equipo, campo, inventario[campo])
            cambios.append(campo)
    return cambios


def alta(token: bytes, inventario: dict, ip, generar=generar_codigo):
    """Da de alta (o recupera) el equipo dueño del token. Devuelve (equipo, nuevo).

    Idempotente: el mismo token siempre devuelve el mismo equipo y código, también ante
    altas simultáneas. Un equipo dado de baja no vuelve a darse de alta solo.
    """
    digest = hash_token(token)
    existente = Equipo.objects.filter(token_hash=digest).first()
    if existente is None:
        ahora = timezone.now()
        for _ in range(INTENTOS_CODIGO):
            try:
                with transaction.atomic():
                    equipo = Equipo(token_hash=digest, codigo=generar(), ultima_senal=ahora,
                                    en_linea_desde=ahora, ultima_ip=ip)
                    _aplicar_inventario(equipo, inventario)
                    equipo.save(force_insert=True)
                return equipo, True
            except IntegrityError:
                # O bien otra solicitud dio de alta el mismo token a la vez (se devuelve ese
                # equipo), o bien el código ya existía (se prueba otro).
                existente = Equipo.objects.filter(token_hash=digest).first()
                if existente is not None:
                    break
        else:
            raise SinCodigoDisponible()
    if existente.baja is not None:
        raise EquipoDadoDeBaja()
    senal(existente, inventario, ip)
    return existente, False


def buscar_por_token(token: bytes):
    return Equipo.objects.filter(token_hash=hash_token(token)).first()


def senal(equipo, inventario: dict, ip):
    """Registra presencia e inventario técnico. Nunca toca alias ni cliente."""
    if equipo.baja is not None:
        raise EquipoDadoDeBaja()
    cambios = _aplicar_inventario(equipo, inventario)
    ahora = timezone.now()
    if not equipo.ultima_senal or equipo.ultima_senal < online_cutoff(ahora) or not equipo.en_linea_desde:
        equipo.en_linea_desde = ahora
        cambios.append('en_linea_desde')
    equipo.ultima_senal = ahora
    equipo.ultima_ip = ip
    equipo.save(update_fields=cambios + ['ultima_senal', 'ultima_ip'])
    return equipo


def permitir(clave: str, limite: int, ventana_segundos: int) -> bool:
    """Contador atómico compartido entre procesos (PostgreSQL). True si no se superó el límite."""
    ahora = int(time.time())
    ventana = ahora - ahora % ventana_segundos
    with connection.cursor() as cursor:
        cursor.execute(
            'INSERT INTO dispositivos_limitesolicitudes (clave, ventana, cuenta) VALUES (%s, %s, 1) '
            'ON CONFLICT (clave, ventana) DO UPDATE '
            'SET cuenta = dispositivos_limitesolicitudes.cuenta + 1 RETURNING cuenta',
            [clave[:200], ventana])
        cuenta = cursor.fetchone()[0]
        if cuenta == 1:  # primera solicitud de la ventana: limpiar contadores de hace más de un día
            cursor.execute('DELETE FROM dispositivos_limitesolicitudes WHERE ventana < %s', [ahora - 86400])
    return cuenta <= limite
