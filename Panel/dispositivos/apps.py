from django.apps import AppConfig
from django.db.models.signals import post_migrate

# Roles iniciales (grupos de Django). Se pueden ajustar desde Administración > Roles.
ROLES = {
    'Técnico': ['view_equipo', 'view_cliente'],
    'Supervisor': ['view_equipo', 'change_equipo', 'view_cliente', 'add_cliente', 'change_cliente'],
    'Administrador': ['view_equipo', 'change_equipo', 'dar_baja_equipo',
                      'view_cliente', 'add_cliente', 'change_cliente', 'delete_cliente', 'change_serverconfig', 'add_releasedraft'],
}


def crear_roles(sender, **kwargs):
    from django.contrib.auth.models import Group, Permission
    for nombre, codigos in ROLES.items():
        grupo, creado = Group.objects.get_or_create(name=nombre)
        if creado:  # no pisar los cambios que un administrador haya hecho después
            grupo.permissions.set(Permission.objects.filter(content_type__app_label='dispositivos',
                                                            codename__in=codigos))


class DispositivosConfig(AppConfig):
    default_auto_field = 'django.db.models.BigAutoField'
    name = 'dispositivos'
    verbose_name = 'Dispositivos'

    def ready(self):
        post_migrate.connect(crear_roles, sender=self)
