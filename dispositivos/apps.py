from django.apps import AppConfig
from django.db.models.signals import post_migrate

# Roles iniciales (grupos de Django). Se ajustan desde el panel, en Roles.
GESTION_CUENTAS = ['auth.view_user', 'auth.add_user', 'auth.change_user', 'auth.delete_user',
                   'auth.view_group', 'auth.add_group', 'auth.change_group', 'auth.delete_group']
ROLES = {
    'Técnico': ['view_equipo', 'view_cliente', 'relay.view_sesion'],
    'Supervisor': ['view_equipo', 'change_equipo', 'view_cliente', 'add_cliente', 'change_cliente',
                   'relay.view_sesion'],
    'Administrador': ['view_equipo', 'change_equipo', 'dar_baja_equipo', 'delete_equipo', 'ver_contrasenas',
                      'relay.view_sesion', 'relay.gestionar_ids',
                      'view_cliente', 'add_cliente', 'change_cliente', 'delete_cliente', 'change_serverconfig',
                      'add_releasedraft', *GESTION_CUENTAS],
}


def buscar_permisos(Permission, codigos):
    from django.db.models import Q
    condicion = Q(pk__in=[])
    for codigo in codigos:
        app, nombre = codigo.split('.') if '.' in codigo else ('dispositivos', codigo)
        condicion |= Q(content_type__app_label=app, codename=nombre)
    return Permission.objects.filter(condicion)


def crear_roles(sender, **kwargs):
    # Después de la instalación, migrar no debe recrear un rol eliminado o renombrado.
    # flush (incluidas las pruebas) no envía plan y vuelve a cargar los datos iniciales.
    if 'plan' in kwargs and not any(m.app_label == 'dispositivos' and m.name == '0001_initial'
                                    and not backwards for m, backwards in kwargs['plan']):
        return
    from django.apps import apps
    from django.contrib.auth.management import create_permissions
    from django.contrib.auth.models import Group, Permission
    # Los roles usan permisos de otras apps (relay) cuyos permisos todavía no se crearon.
    for config in apps.get_app_configs():
        create_permissions(config, verbosity=0)
    for nombre, codigos in ROLES.items():
        grupo, creado = Group.objects.get_or_create(name=nombre)
        if creado:  # no pisar los cambios que un administrador haya hecho después
            grupo.permissions.set(buscar_permisos(Permission, codigos))


class DispositivosConfig(AppConfig):
    default_auto_field = 'django.db.models.BigAutoField'
    name = 'dispositivos'
    verbose_name = 'Dispositivos'

    def ready(self):
        from . import secretos  # Registra la comprobación de despliegue.
        post_migrate.connect(crear_roles, sender=self)
