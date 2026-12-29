"""Entrada 048: separar la sesión iniciada en la app (sesion_cuenta) de los equipos agregados a una cuenta.

Hasta la 047 iniciar sesión en la app agregaba el equipo a esa cuenta. En producción no hubo ninguna
vinculación explícita (el registro de auditoría no tiene ninguna), así que todos los vínculos existentes pasan a
ser solo «sesión iniciada» y cada usuario agrega sus equipos desde la app.
"""
import django.db.models.deletion
from django.conf import settings
from django.db import migrations, models


def separar(apps, schema_editor):
    Equipo = apps.get_model('dispositivos', 'Equipo')
    Equipo.objects.filter(cuenta__isnull=False).update(sesion_cuenta=models.F('cuenta'), cuenta=None)


def unir(apps, schema_editor):
    Equipo = apps.get_model('dispositivos', 'Equipo')
    Equipo.objects.filter(cuenta__isnull=True, sesion_cuenta__isnull=False).update(cuenta=models.F('sesion_cuenta'))


class Migration(migrations.Migration):

    dependencies = [
        migrations.swappable_dependency(settings.AUTH_USER_MODEL),
        ('dispositivos', '0010_secciones_panel'),
    ]

    operations = [
        migrations.AddField(
            model_name='equipo',
            name='sesion_cuenta',
            field=models.ForeignKey(blank=True, editable=False, null=True,
                                    on_delete=django.db.models.deletion.SET_NULL, related_name='equipos_con_sesion',
                                    to=settings.AUTH_USER_MODEL, verbose_name='sesión iniciada en la app'),
        ),
        migrations.RunPython(separar, unir),
    ]
