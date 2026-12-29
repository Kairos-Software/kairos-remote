"""Configuración del panel de Kairos Remote.

KAIROS_ENTORNO=desarrollo (predeterminado): PostgreSQL local de pg_local.py, claves generadas en
%LOCALAPPDATA%\\KairosRemote\\panel y solo 127.0.0.1.
KAIROS_ENTORNO=produccion: todo sale de variables de entorno (ver .env.example y docs/PANEL.md) y se exige
HTTPS. Nunca se guardan secretos en el repositorio.
"""
import os
import secrets
from pathlib import Path

from django.core.exceptions import ImproperlyConfigured

from proyecto.entorno import cargar as cargar_entorno

BASE_DIR = Path(__file__).resolve().parent.parent
# Variables de entorno desde .env y .env.<entorno> en la raíz (ver .env.example). Las variables
# ya definidas en el sistema tienen prioridad.
cargar_entorno(BASE_DIR)
ENTORNO = os.environ.get('KAIROS_ENTORNO', 'desarrollo')
if ENTORNO not in ('desarrollo', 'produccion', 'prueba'):
    # Un nombre mal escrito (por ejemplo, "production") no debe arrancar en modo desarrollo.
    raise ImproperlyConfigured(f'KAIROS_ENTORNO={ENTORNO!r} no es válido: usar desarrollo, produccion o prueba.')
PRODUCCION = ENTORNO == 'produccion'
CASA_LOCAL = Path(os.environ.get('LOCALAPPDATA', str(BASE_DIR))) / 'KairosRemote' / 'panel'


def _secreto_local(nombre):
    archivo = CASA_LOCAL / nombre
    if not archivo.exists():
        archivo.parent.mkdir(parents=True, exist_ok=True)
        archivo.write_text(secrets.token_urlsafe(50), encoding='ascii')
    return archivo.read_text(encoding='ascii').strip()


if PRODUCCION:
    SECRET_KEY = os.environ['KAIROS_SECRET_KEY']
    DEBUG = False
    ALLOWED_HOSTS = [h.strip() for h in os.environ.get(
        'KAIROS_HOSTS', 'kairosremote.grupokairosarg.com').split(',') if h.strip()]
    CSRF_TRUSTED_ORIGINS = [f'https://{h}' for h in ALLOWED_HOSTS]
    SESSION_COOKIE_SECURE = True
    CSRF_COOKIE_SECURE = True
    SECURE_SSL_REDIRECT = True
    SECURE_HSTS_SECONDS = 31536000
    SECURE_PROXY_SSL_HEADER = ('HTTP_X_FORWARDED_PROTO', 'https')
    _clave_db = os.environ['KAIROS_DB_CLAVE']
    # Sin esto, con DEBUG apagado Django no muestra el detalle de los errores 500. Van a la salida
    # del proceso, que systemd guarda (journalctl).
    LOGGING = {
        'version': 1,
        'disable_existing_loggers': False,
        'handlers': {'salida': {'class': 'logging.StreamHandler'}},
        'root': {'handlers': ['salida'], 'level': 'WARNING'},
    }
else:
    SECRET_KEY = os.environ.get('KAIROS_SECRET_KEY') or _secreto_local('django.secret')
    DEBUG = os.environ.get('KAIROS_DEBUG', '1') == '1'
    ALLOWED_HOSTS = ['127.0.0.1', 'localhost', 'testserver']
    _archivo_db = CASA_LOCAL / 'pg.secret'
    _clave_db = os.environ.get('KAIROS_DB_CLAVE') or (
        _archivo_db.read_text(encoding='ascii').strip() if _archivo_db.exists() else '')

DATABASES = {
    'default': {
        'ENGINE': 'django.db.backends.postgresql',
        'NAME': os.environ.get('KAIROS_DB_NOMBRE', 'kairos_panel'),
        'USER': os.environ.get('KAIROS_DB_USUARIO', 'kr_panel'),
        'PASSWORD': _clave_db,
        'HOST': os.environ.get('KAIROS_DB_HOST', '127.0.0.1'),
        'PORT': os.environ.get('KAIROS_DB_PUERTO', '5432' if PRODUCCION else '55440'),
        'CONN_MAX_AGE': 60,
    }
}

INSTALLED_APPS = [
    'django.contrib.auth',
    'django.contrib.contenttypes',
    'django.contrib.sessions',
    'django.contrib.messages',
    'django.contrib.staticfiles',
    'dispositivos',
    'api',
    'usuarios',
    'relay',
]

MIDDLEWARE = [
    'django.middleware.security.SecurityMiddleware',
    'django.contrib.sessions.middleware.SessionMiddleware',
    'django.middleware.common.CommonMiddleware',
    'django.middleware.csrf.CsrfViewMiddleware',
    'django.contrib.auth.middleware.AuthenticationMiddleware',
    'proyecto.panel.PanelMiddleware',
    'django.contrib.messages.middleware.MessageMiddleware',
    'django.middleware.clickjacking.XFrameOptionsMiddleware',
]

ROOT_URLCONF = 'proyecto.urls'
WSGI_APPLICATION = 'proyecto.wsgi.application'

TEMPLATES = [
    {
        'BACKEND': 'django.template.backends.django.DjangoTemplates',
        'DIRS': [BASE_DIR / 'templates'],
        'APP_DIRS': True,
        'OPTIONS': {
            'context_processors': [
                'django.template.context_processors.request',
                'django.contrib.auth.context_processors.auth',
                'django.contrib.messages.context_processors.messages',
            ],
        },
    },
]

AUTH_PASSWORD_VALIDATORS = [
    {'NAME': 'django.contrib.auth.password_validation.UserAttributeSimilarityValidator'},
    {'NAME': 'django.contrib.auth.password_validation.MinimumLengthValidator', 'OPTIONS': {'min_length': 10}},
    {'NAME': 'django.contrib.auth.password_validation.CommonPasswordValidator'},
    {'NAME': 'django.contrib.auth.password_validation.NumericPasswordValidator'},
]

LANGUAGE_CODE = 'es-ar'
TIME_ZONE = 'America/Argentina/Buenos_Aires'
USE_I18N = True
USE_TZ = True

STATIC_URL = '/static/'
STATICFILES_DIRS = [BASE_DIR / 'static']
STATIC_ROOT = BASE_DIR / 'staticfiles'
DEFAULT_AUTO_FIELD = 'django.db.models.BigAutoField'

LOGIN_URL = 'ingresar'
LOGIN_REDIRECT_URL = 'equipos'
LOGOUT_REDIRECT_URL = 'ingresar'

X_FRAME_OPTIONS = 'DENY'
SECURE_CONTENT_TYPE_NOSNIFF = True
SECURE_REFERRER_POLICY = 'same-origin'
SESSION_COOKIE_HTTPONLY = True

KAIROS_CLAVE_SECRETOS = os.environ.get('KAIROS_CLAVE_SECRETOS', '')

# Parámetros propios de Kairos Remote.
KAIROS = {
    # Un equipo figura "en línea" si envió señal en este plazo. La app la envía cada INTERVALO_SENAL.
    'ONLINE_SEGUNDOS': int(os.environ.get('KAIROS_ONLINE_SEGUNDOS', '60')),
    'INTERVALO_SENAL': 30,
    # Límites por IP para la API pública de los dispositivos.
    'ALTAS_POR_HORA_IP': int(os.environ.get('KAIROS_ALTAS_POR_HORA_IP', '60')),
    'SENALES_POR_MINUTO_IP': int(os.environ.get('KAIROS_SENALES_POR_MINUTO_IP', '600')),
    # Clave opcional que el instalador incluye para que solo la app oficial pueda darse de alta.
    # No es un secreto fuerte (viaja dentro del instalador): solo frena altas casuales.
    'CLAVE_ALTA': os.environ.get('KAIROS_CLAVE_ALTA', ''),
    # IP exactas de proxies propios (Nginx) cuyo encabezado X-Real-IP se acepta.
    'PROXIES_CONFIABLES': [p.strip() for p in os.environ.get('KAIROS_PROXIES_CONFIABLES', '').split(',') if p.strip()],
    # Relay de sesiones (manage.py relay). Sin certificado solo arranca en 127.0.0.1 y fuera de producción.
    'RELAY_ESCUCHAR': os.environ.get('KAIROS_RELAY_ESCUCHAR', '0.0.0.0' if PRODUCCION else '127.0.0.1'),
    'RELAY_PUERTO': int(os.environ.get('KAIROS_RELAY_PUERTO', '8443')),
    'RELAY_CERTIFICADO': os.environ.get('KAIROS_RELAY_CERTIFICADO', ''),
    'RELAY_CLAVE': os.environ.get('KAIROS_RELAY_CLAVE', ''),
}
