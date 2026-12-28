"""Los roles existentes (Técnico, Supervisor y Administrador) ven el historial de sesiones."""
from django.db import migrations

ROLES = ['Técnico', 'Supervisor', 'Administrador']


def adelante(apps, schema_editor):
    from django.contrib.auth.management import create_permissions
    for config in apps.get_app_configs():
        config.models_module = True
        create_permissions(config, apps=apps, verbosity=0)
        config.models_module = None
    Group = apps.get_model('auth', 'Group')
    Permission = apps.get_model('auth', 'Permission')
    permiso = Permission.objects.filter(content_type__app_label='relay', codename='view_sesion').first()
    if permiso is None:
        return
    for grupo in Group.objects.filter(name__in=ROLES):
        grupo.permissions.add(permiso)


class Migration(migrations.Migration):
    dependencies = [
        ('relay', '0001_initial'),
        ('auth', '0012_alter_user_first_name_max_length'),
        ('contenttypes', '0002_remove_content_type_name'),
    ]
    operations = [migrations.RunPython(adelante, migrations.RunPython.noop)]
