"""La eliminación definitiva libera el ID. Las bajas mantienen su reserva."""
import django.core.validators
from django.db import migrations, models

RELEASE_IDS = """
CREATE OR REPLACE FUNCTION kairos_equipo_inmutable() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
  IF TG_OP = 'DELETE' THEN
    IF current_setting('kairos.eliminar_equipo', true) IS DISTINCT FROM 'si' THEN
      RAISE EXCEPTION 'Se requiere una eliminación explícita del panel';
    END IF;
    RETURN OLD;
  ELSIF TG_OP = 'UPDATE' AND (NEW.id <> OLD.id OR NEW.codigo <> OLD.codigo
     OR NEW.token_hash <> OLD.token_hash OR NEW.alta <> OLD.alta) THEN
    RAISE EXCEPTION 'El ID público y la identidad de un equipo no cambian';
  END IF;
  RETURN NEW;
END;
$$;
DELETE FROM dispositivos_codigos_retirados;
"""


class Migration(migrations.Migration):

    dependencies = [
        ('dispositivos', '0008_numeros_permisos_y_reserva'),
    ]

    operations = [
        migrations.RunSQL(RELEASE_IDS),
        migrations.AddField(
            model_name='equipo',
            name='bateria',
            field=models.PositiveSmallIntegerField(blank=True, null=True, validators=[django.core.validators.MaxValueValidator(100)], verbose_name='batería'),
        ),
        migrations.AddField(
            model_name='equipo',
            name='cargando',
            field=models.BooleanField(blank=True, null=True),
        ),
        migrations.AddField(
            model_name='equipo',
            name='en_linea_desde',
            field=models.DateTimeField(blank=True, null=True, verbose_name='en línea desde'),
        ),
    ]
