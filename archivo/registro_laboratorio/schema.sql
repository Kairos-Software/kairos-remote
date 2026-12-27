CREATE TABLE IF NOT EXISTS devices (
    installation_id TEXT PRIMARY KEY NOT NULL CHECK(length(installation_id)=36),
    code INTEGER UNIQUE NOT NULL CHECK(code BETWEEN 100000000 AND 999999999),
    registered_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
    disabled INTEGER NOT NULL DEFAULT 0 CHECK(disabled IN (0,1))
) STRICT;

CREATE TRIGGER IF NOT EXISTS fixed_identity
BEFORE UPDATE OF installation_id,code ON devices
BEGIN SELECT RAISE(ABORT,'Identidad permanente'); END;

CREATE TRIGGER IF NOT EXISTS keep_reservation
BEFORE DELETE ON devices
BEGIN SELECT RAISE(ABORT,'Desactivar en lugar de eliminar'); END;
