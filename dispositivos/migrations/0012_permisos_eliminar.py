"""Solo el Administrador que todavía edita usuarios recibe los dos permisos nuevos."""
from django.db import migrations


def adelante(apps, schema_editor):
    Group = apps.get_model('auth', 'Group')
    Permission = apps.get_model('auth', 'Permission')
    db = schema_editor.connection.alias
    admin = Group.objects.using(db).filter(
        name='Administrador', permissions__content_type__app_label='auth',
        permissions__codename='change_user').first()
    if admin:
        permisos = Permission.objects.using(db).filter(
            content_type__app_label='auth', codename__in=['delete_user', 'delete_group'])
        admin.permissions.add(*permisos)


class Migration(migrations.Migration):
    dependencies = [('dispositivos', '0011_sesion_cuenta')]
    operations = [migrations.RunPython(adelante, migrations.RunPython.noop)]
