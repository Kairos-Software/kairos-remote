"""manage.py relay: servicio de encuentro y retransmisión de sesiones (ver relay/servidor.py).

En el servidor corre como servicio de systemd con certificado de Let's Encrypt (TLS 1.3).
Sin certificado solo arranca en este equipo (127.0.0.1) y fuera de producción, para pruebas.
"""
import asyncio
import ipaddress
import logging

from django.conf import settings
from django.core.management.base import BaseCommand, CommandError

from relay.servidor import Relay, contexto_tls, servir


def configurar_registro():
    """Mensajes del relay (conexiones y sesiones) en la salida, también en producción.

    En producción settings.LOGGING deja la raíz en WARNING (para los errores 500): sin esto, los
    INFO del relay no llegarían a journalctl. En desarrollo basicConfig agrega la salida.
    """
    logging.basicConfig(level=logging.INFO, format='%(asctime)s %(levelname)s %(message)s')
    logging.getLogger('kairos.relay').setLevel(logging.INFO)


def es_local(host: str) -> bool:
    if host == 'localhost':
        return True
    try:
        return ipaddress.ip_address(host).is_loopback
    except ValueError:
        return False


class Command(BaseCommand):
    help = 'Servicio de encuentro y retransmisión de sesiones remotas (relay).'

    def add_arguments(self, parser):
        k = settings.KAIROS
        parser.add_argument('--escuchar', default=k['RELAY_ESCUCHAR'], help='dirección IP donde escuchar')
        parser.add_argument('--puerto', type=int, default=k['RELAY_PUERTO'])
        parser.add_argument('--certificado', default=k['RELAY_CERTIFICADO'], help='cadena PEM (fullchain.pem)')
        parser.add_argument('--clave', default=k['RELAY_CLAVE'], help='clave privada PEM (privkey.pem)')
        parser.add_argument('--espera-respuesta', type=int, default=60,
                            help='segundos que tiene el equipo asistido para aceptar')

    def handle(self, *args, **o):
        configurar_registro()
        if not 1 <= o['puerto'] <= 65535:
            raise CommandError('Puerto inválido.')
        if not 10 <= o['espera_respuesta'] <= 300:
            raise CommandError('--espera-respuesta debe estar entre 10 y 300 segundos.')
        contexto = None
        if o['certificado'] or o['clave']:
            if not (o['certificado'] and o['clave']):
                raise CommandError('Hacen falta --certificado y --clave juntos.')
            try:
                contexto = contexto_tls(o['certificado'], o['clave'])
            except (OSError, ValueError) as error:
                raise CommandError(f'No se pudo cargar el certificado: {error}') from error
        elif settings.PRODUCCION or not es_local(o['escuchar']):
            raise CommandError('Sin certificado el relay solo arranca en 127.0.0.1 y fuera de producción.')
        relay = Relay(espera_respuesta=o['espera_respuesta'])
        try:
            asyncio.run(servir(relay, o['escuchar'], o['puerto'], contexto))
        except KeyboardInterrupt:
            pass
