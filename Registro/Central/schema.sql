BEGIN;
CREATE SCHEMA IF NOT EXISTS kairos;
CREATE TABLE IF NOT EXISTS kairos.installations(
 id uuid PRIMARY KEY,
 token_hash bytea NOT NULL UNIQUE CHECK(octet_length(token_hash)=32),
 enrolled_at timestamptz NOT NULL DEFAULT now(),
 disabled_at timestamptz
);
CREATE TABLE IF NOT EXISTS kairos.reservations(
 installation_id uuid PRIMARY KEY REFERENCES kairos.installations(id),
 code integer NOT NULL UNIQUE CHECK(code BETWEEN 100000000 AND 999999999
 AND code NOT IN (563192748,842593271,273186429)),
 assigned_at timestamptz NOT NULL DEFAULT now()
);
CREATE OR REPLACE FUNCTION kairos.immutable() RETURNS trigger LANGUAGE plpgsql AS $$
BEGIN RAISE EXCEPTION 'Reservas permanentes'; END;
$$;
CREATE OR REPLACE TRIGGER fixed_code BEFORE UPDATE OR DELETE ON kairos.reservations
FOR EACH ROW EXECUTE FUNCTION kairos.immutable();
CREATE OR REPLACE VIEW kairos.active_devices AS
 SELECT r.code, r.installation_id
 FROM kairos.reservations r JOIN kairos.installations i ON i.id=r.installation_id
 WHERE i.disabled_at IS NULL;
COMMIT;

