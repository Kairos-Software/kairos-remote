"""Protección en la propia base (PostgreSQL): el ID público y la identidad de un equipo no
cambian y las filas no se borran (las bajas son lógicas). Rige también para accesos que no
pasen por Django."""
from django.db import migrations

CREAR = r"""
CREATE OR REPLACE FUNCTION kairos_equipo_inmutable() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN
  IF TG_OP = 'DELETE' THEN
    RAISE EXCEPTION 'Los equipos no se borran: se dan de baja y su ID queda reservado';
  END IF;
  IF NEW.id <> OLD.id OR NEW.codigo <> OLD.codigo OR NEW.token_hash <> OLD.token_hash
     OR NEW.alta <> OLD.alta THEN
    RAISE EXCEPTION 'El ID público y la identidad de un equipo no cambian';
  END IF;
  RETURN NEW;
END;
$$;
CREATE TRIGGER equipo_inmutable BEFORE UPDATE OR DELETE ON dispositivos_equipo
FOR EACH ROW EXECUTE FUNCTION kairos_equipo_inmutable();
"""

QUITAR = r"""
DROP TRIGGER IF EXISTS equipo_inmutable ON dispositivos_equipo;
DROP FUNCTION IF EXISTS kairos_equipo_inmutable();
"""


class Migration(migrations.Migration):
    dependencies = [('dispositivos', '0001_initial')]
    operations = [migrations.RunSQL(CREAR, QUITAR)]
