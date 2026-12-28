"""El rol Administrador usa el Gestor de IDs (entrada 032)."""
from django.db import migrations


def adelante(apps, schema_editor):
    from django.contrib.auth.management import create_permissions
    for config in apps.get_app_configs():
        config.models_module = True
        create_permissions(config, apps=apps, verbosity=0)
        config.models_module = None
    Group = apps.get_model('auth', 'Group')
    Permission = apps.get_model('auth', 'Permission')
    permiso = Permission.objects.filter(content_type__app_label='relay', codename='gestionar_ids').first()
    if permiso is None:
        return
    for grupo in Group.objects.filter(name='Administrador'):
        grupo.permissions.add(permiso)


class Migration(migrations.Migration):
    dependencies = [
        ('relay', '0003_permiso_gestor_ids'),
        ('dispositivos', '0006_hardware_y_relay'),
    ]
    operations = [migrations.RunPython(adelante, migrations.RunPython.noop)]
