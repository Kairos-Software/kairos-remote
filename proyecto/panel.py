"""Menú y acceso al panel web. La API de las aplicaciones conserva sus propios permisos."""
from dataclasses import dataclass, replace
from functools import cached_property, wraps

from django.contrib.auth.decorators import login_required
from django.core.exceptions import PermissionDenied
from django.urls import reverse

from dispositivos.models import PanelText


@dataclass(frozen=True)
class Section:
    key: str
    name: str
    group: str
    url: str
    icon: str
    permission: str
    description: str
    admin_default: bool = False
    heading: str = ''
    public: bool = False


SECTIONS = (
    Section('equipos', 'Equipos', 'Soporte', 'equipos', 'tablero', 'dispositivos.view_equipo',
            'Cada instalación de Kairos Remote aparece sola al abrir la aplicación por primera vez. '
            'El estado se actualiza en vivo.'),
    Section('clientes', 'Clientes', 'Soporte', 'clients', 'clientes', 'dispositivos.view_cliente',
            'Buscá un contacto, consultá sus equipos o actualizá sus datos.'),
    Section('sesiones', 'Sesiones', 'Soporte', 'sesiones', 'reloj', 'relay.view_sesion',
            'Cada pedido de asistencia queda registrado: quién lo hizo, a qué equipo, qué permisos '
            'se concedieron y cómo terminó.'),
    Section('descargas', 'Descargas', 'Soporte', 'downloads', 'descarga', '',
            'Conectate a otra pantalla y resolvé el problema junto a quien está del otro lado.', public=True),
    Section('gestor', 'Gestor de IDs', 'Plataforma', 'gestor_ids', 'huella', 'relay.gestionar_ids',
            'Todos los IDs de conexión registrados: cuáles están conectados al relay o en sesión ahora, '
            'y el equipo, el hardware y los usuarios que informa cada uno.', admin_default=True),
    Section('versiones', 'Versiones', 'Plataforma', 'versions', 'versiones', 'dispositivos.view_equipo',
            'Qué versión usa cada equipo y los paquetes en revisión. Sin firma verificada, ningún paquete '
            'se distribuye a los equipos.', admin_default=True, heading='Versiones de la app'),
    Section('configuracion', 'Configuración', 'Plataforma', 'server_config', 'ajustes',
            'dispositivos.change_serverconfig', 'Ajustes comunes a todos los equipos. Los ajustes personales '
            'se cambian en la aplicación de cada dispositivo.', admin_default=True, heading='Configuración del servidor'),
    Section('usuarios', 'Usuarios', 'Accesos', 'usuarios', 'usuarios', 'auth.view_user',
            'Personas que pueden ingresar al panel. Lo que cada una puede hacer depende de sus roles.',
            admin_default=True),
    Section('roles', 'Roles y permisos', 'Accesos', 'roles', 'escudo', 'auth.view_group',
            'Cada rol reúne permisos. Un usuario puede tener varios roles y suma los permisos de todos.',
            admin_default=True),
)
BY_KEY = {section.key: section for section in SECTIONS}
ADMIN_ROLE = 'Administrador'


def default_sections(name):
    return [s.key for s in SECTIONS if not s.admin_default or name == ADMIN_ROLE]


def enabled_sections(groups):
    # Los grupos creados por post_migrate o fuera del editor también heredan los valores iniciales.
    enabled = set()
    for name, sections in groups.values_list('name', 'panel_visibility__sections'):
        enabled.update(default_sections(name) if sections is None else sections)
    return enabled


def visible_sections(user):
    if user.is_superuser:
        return set(BY_KEY)
    if not user.is_authenticated:
        return {s.key for s in SECTIONS if s.public}
    enabled = enabled_sections(user.groups)
    return {s.key for s in SECTIONS if s.key in enabled and
            (not s.permission or user.has_perm(s.permission))}


class Panel:
    """Se calcula solo lo que se usa y se comparte entre la vista y su plantilla."""
    def __init__(self, request):
        self.request = request

    @cached_property
    def visible(self):
        return visible_sections(self.request.user)

    @cached_property
    def can_customize(self):
        user = self.request.user
        return 'roles' in self.visible and (user.is_superuser or user.groups.filter(name=ADMIN_ROLE).exists())

    @property
    def home(self):
        return next((s.url for s in SECTIONS if s.key in self.visible), 'mi_cuenta')

    @cached_property
    def texts(self):
        return PanelText.objects.in_bulk()

    @cached_property
    def sections(self):
        result = {}
        for section in SECTIONS:
            text = self.texts.get(section.key)
            if text:
                section = replace(section, name=text.name or section.name, heading=text.name or section.heading,
                                  description=text.description or section.description)
            result[section.key] = section
        return result

    @property
    def menu(self):
        return [s for s in self.sections.values() if s.key in self.visible]


class PanelMiddleware:
    def __init__(self, get_response):
        self.get_response = get_response

    def __call__(self, request):
        request.panel = Panel(request)
        response = self.get_response(request)
        # El inicio y el ingreso apuntan a Equipos. Evitar un 403 al entrar con un rol restringido.
        if (response.status_code == 302 and request.resolver_match
                and (request.path_info == '/' or request.resolver_match.url_name == 'ingresar')
                and request.user.is_authenticated and response.get('Location') == reverse('equipos')):
            response['Location'] = reverse(request.panel.home)
        return response


def section_required(key):
    section = BY_KEY[key]

    def decorate(view):
        @wraps(view)
        def checked(request, *args, **kwargs):
            if key not in request.panel.visible:
                raise PermissionDenied
            return view(request, *args, **kwargs)

        return checked if section.public else login_required(checked)
    return decorate
