"""Registro de desarrollo. El número público identifica, nunca concede acceso."""
import os
import secrets
import sqlite3
import uuid
from contextlib import closing
from pathlib import Path

SCHEMA = Path(__file__).with_name("schema.sql").read_text(encoding="utf-8-sig")
EXAMPLES = {563192748, 842593271, 273186429}


def candidate():
    return secrets.randbelow(900_000_000) + 100_000_000


def register(path, installation, generate=candidate):
    key = str(uuid.UUID(str(installation)))
    with closing(sqlite3.connect(path, timeout=15)) as db:
        db.executescript(SCHEMA)
        with db:
            db.execute("BEGIN IMMEDIATE")
            row = db.execute("SELECT code, disabled FROM devices WHERE installation_id=?", (key,)).fetchone()
            if row:
                if row[1]:
                    raise PermissionError("Registro desactivado")
                return row[0]
            for _ in range(64):
                code = generate()
                if code in EXAMPLES:
                    continue
                result = db.execute(
                    "INSERT INTO devices(installation_id,code) VALUES (?,?) ON CONFLICT(code) DO NOTHING",
                    (key, code))
                if result.rowcount:
                    return code
            raise RuntimeError("No se pudo reservar un código")


def identity(folder):
    folder.mkdir(parents=True, exist_ok=True)
    with closing(sqlite3.connect(folder / "installation.sqlite3")) as db, db:
        db.execute("CREATE TABLE IF NOT EXISTS local_identity (slot INTEGER PRIMARY KEY CHECK(slot=1), id TEXT NOT NULL)")
        db.execute("INSERT OR IGNORE INTO local_identity VALUES(1,?)", (str(uuid.uuid4()),))
        return db.execute("SELECT id FROM local_identity WHERE slot=1").fetchone()[0]


if __name__ == "__main__":
    data = Path(os.environ["LOCALAPPDATA"]) / "KairosRemote"
    print(register(data / "registry.sqlite3", identity(data)))
