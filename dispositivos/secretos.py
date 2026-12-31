"""Cifrado de las dos contraseñas manuales de cada ficha."""
import base64
import hmac
import logging

from cryptography.fernet import Fernet
from django.conf import settings
from django.core.checks import Error, Warning, register

audit = logging.getLogger('dispositivos.auditoria')


def audit_password(user, device, kind, action='Consulta'):
    audit.warning('%s de contraseña · usuario=%r pk=%s equipo=%s tipo=%s',
                  action, user.get_username(), user.pk, device.codigo, kind)


def audit_device_password(device, action):
    """Entrada 054: la contraseña de acceso la informó el propio equipo (sin usuario del panel)."""
    audit.warning('%s de contraseña desde el equipo · equipo=%s tipo=remoto', action, device.codigo)


def audit_link(user, device, link):
    """Entrada 044: quién vinculó o desvinculó un equipo de su cuenta desde la app."""
    audit.warning('%s de equipo · usuario=%r pk=%s equipo=%s', 'Vinculación' if link else 'Desvinculación',
                  user.get_username(), user.pk, device.codigo)


def cipher():
    key = settings.KAIROS_CLAVE_SECRETOS
    if not key:
        digest = hmac.digest(settings.SECRET_KEY.encode(), b'kairos-remote/secretos/v1', 'sha256')
        key = base64.urlsafe_b64encode(digest)
    return Fernet(key)


@register(deploy=True)
def check_secret_key(app_configs, **kwargs):
    if not settings.KAIROS_CLAVE_SECRETOS:
        return [Warning('Sin KAIROS_CLAVE_SECRETOS se deriva la clave de SECRET_KEY. '
                        'Si la cambiás, perderás acceso a las contraseñas.', id='dispositivos.W001')]
    try:
        cipher()
    except (ValueError, TypeError):
        return [Error('KAIROS_CLAVE_SECRETOS debe ser una clave Fernet.', id='dispositivos.E001')]
    return []
