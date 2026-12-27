"""El rol Administrador gestiona usuarios y roles desde el panel (ya no existe /admin/) y recibe
los permisos de configuración y versiones que apps.ROLES ya preveía."""
from django.db import migrations

CODIGOS = ['view_user', 'add_user', 'change_user', 'view_group', 'add_group', 'change_group']


def adelante(apps, schema_editor):
    from django.contrib.auth.management import create_permissions
    for config in apps.get_app_configs():
        config.models_module = True
        create_permissions(config, apps=apps, verbosity=0)
        config.models_module = None
    Group = apps.get_model('auth', 'Group')
    Permission = apps.get_model('auth', 'Permission')
    permisos = list(Permission.objects.filter(content_type__app_label='auth', codename__in=CODIGOS))
    # Permisos previstos para el Administrador en apps.ROLES que se agregaron después de crear el rol.
    permisos += list(Permission.objects.filter(content_type__app_label='dispositivos',
                                               codename__in=['change_serverconfig', 'add_releasedraft']))
    for grupo in Group.objects.filter(name='Administrador'):
        grupo.permissions.add(*permisos)


class Migration(migrations.Migration):
    dependencies = [
        ('dispositivos', '0004_releasedraft'),
        ('auth', '0012_alter_user_first_name_max_length'),
        ('contenttypes', '0002_remove_content_type_name'),
    ]
    operations = [migrations.RunPython(adelante, migrations.RunPython.noop)]
