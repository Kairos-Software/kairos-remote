"""Completar clientes, autorizar al Administrador y reservar los IDs eliminados."""
import secrets

from django.db import migrations, models


def populate(apps, schema_editor):
    Client = apps.get_model('dispositivos', 'Cliente')
    if Client.objects.count() > 900000:
        raise RuntimeError('Hay más clientes que números de seis cifras disponibles.')
    used = set()
    for client in Client.objects.all().iterator():
        # Solo la coma distingue con suficiente certeza «Apellido, Nombre» de una razón social.
        last, sep, first = client.nombre.partition(',')
        if sep and first.strip() and last.strip():
            client.apellido, client.nombre = last.strip(), first.strip()
        else:
            client.apellido, client.nombre = client.nombre, ''
        while True:
            number = 100000 + secrets.randbelow(900000)
            if number not in used:
                break
        used.add(number)
        client.numero = number
        client.save(update_fields=['apellido', 'nombre', 'numero'])

    content, _ = apps.get_model('contenttypes', 'ContentType').objects.get_or_create(
        app_label='dispositivos', model='equipo')
    for code, name in [('ver_contrasenas', 'Puede ver las contraseñas de equipos'),
                       ('delete_equipo', 'Puede eliminar equipos')]:
        permission, _ = apps.get_model('auth', 'Permission').objects.get_or_create(
            content_type=content, codename=code, defaults={'name': name})
        for group in apps.get_model('auth', 'Group').objects.filter(name='Administrador'):
            group.permissions.add(permission)


# El permiso de borrado dura solo la transacción de la vista. No se almacena el token eliminado.
RESERVE = """
CREATE TABLE dispositivos_codigos_retirados (codigo integer PRIMARY KEY);
CREATE OR REPLACE FUNCTION kairos_equipo_inmutable() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
  IF TG_OP = 'DELETE' THEN
    IF current_setting('kairos.eliminar_equipo', true) IS DISTINCT FROM 'si' THEN
      RAISE EXCEPTION 'Se requiere una eliminación explícita del panel';
    END IF;
    INSERT INTO dispositivos_codigos_retirados VALUES (OLD.codigo);
    RETURN OLD;
  ELSIF TG_OP = 'INSERT' THEN
    IF EXISTS (SELECT FROM dispositivos_codigos_retirados WHERE codigo = NEW.codigo) THEN
      RAISE unique_violation USING MESSAGE = 'ID reservado';
    END IF;
  ELSIF NEW.id <> OLD.id OR NEW.codigo <> OLD.codigo OR NEW.token_hash <> OLD.token_hash
     OR NEW.alta <> OLD.alta THEN
    RAISE EXCEPTION 'El ID público y la identidad de un equipo no cambian';
  END IF;
  RETURN NEW;
END;
$$;
CREATE TRIGGER equipo_reserva AFTER INSERT ON dispositivos_equipo
FOR EACH ROW EXECUTE FUNCTION kairos_equipo_inmutable();
"""


class Migration(migrations.Migration):
    dependencies = [('dispositivos', '0007_clientes_y_fichas')]
    operations = [
        migrations.RunPython(populate),
        migrations.AlterField(
            model_name='cliente', name='numero',
            field=models.PositiveIntegerField(editable=False, unique=True, verbose_name='número de cliente')),
        migrations.RunSQL(RESERVE),
    ]
