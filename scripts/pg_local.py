"""PostgreSQL de desarrollo del panel (solo esta PC, nunca producción).

Usa los binarios de PostgreSQL 17 del laboratorio (instalados por scripts/preparar-entorno.ps1) y un clúster propio en
%LOCALAPPDATA%\\KairosRemote\\panel\\pgdata, que escucha solo en 127.0.0.1:55440. La contraseña
se genera al crear el clúster y se guarda fuera del repositorio.

    python pg_local.py iniciar | detener | estado
"""
import os
import secrets
import subprocess
import sys
from pathlib import Path

PUERTO = 55440
USUARIO = 'kr_panel'
BASE = 'kairos_panel'
RAIZ = Path(os.environ['LOCALAPPDATA']) / 'KairosRemote'
BIN = RAIZ / 'lab' / 'node_modules' / '@embedded-postgres' / 'windows-x64' / 'native' / 'bin'
CASA = RAIZ / 'panel'
DATOS = CASA / 'pgdata'
CLAVE = CASA / 'pg.secret'
REGISTRO = CASA / 'postgres.log'


def _ejecutar(programa, *argumentos, entrada=None):
    exe = BIN / f'{programa}.exe'
    if not exe.exists():
        sys.exit(f'Faltan los binarios de PostgreSQL en {BIN}. Ejecutar scripts\\preparar-entorno.ps1')
    return subprocess.run([str(exe), *argumentos], input=entrada, text=True, capture_output=True)


def clave():
    return CLAVE.read_text(encoding='ascii').strip()


def estado():
    r = _ejecutar('pg_ctl', '-D', str(DATOS), 'status')
    return r.returncode == 0


def iniciar():
    CASA.mkdir(parents=True, exist_ok=True)
    if not DATOS.exists():
        if not CLAVE.exists():
            CLAVE.write_text(secrets.token_hex(24), encoding='ascii')
        # Proveedor builtin C.UTF-8 (PostgreSQL 17): mayúsculas y minúsculas Unicode, para que
        # las búsquedas sin distinguir mayúsculas funcionen con acentos (Óptica = óptica).
        r = _ejecutar('initdb', '-D', str(DATOS), '-U', USUARIO, f'--pwfile={CLAVE}',
                      '-A', 'scram-sha-256', '--encoding=UTF8', '--locale=C',
                      '--locale-provider=builtin', '--builtin-locale=C.UTF-8')
        if r.returncode != 0:
            sys.exit(r.stdout + r.stderr)
    if not estado():
        # Sin capturar la salida: el servidor queda vivo heredando las tuberías y
        # subprocess esperaría para siempre su cierre. La salida va a REGISTRO (-l).
        r = subprocess.run([str(BIN / 'pg_ctl.exe'), '-D', str(DATOS), '-l', str(REGISTRO),
                            '-o', f'-h 127.0.0.1 -p {PUERTO}', '-w', 'start'],
                           stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if r.returncode != 0:
            sys.exit(f'No se pudo iniciar PostgreSQL. Revisar {REGISTRO}')
    # El paquete embebido no trae psql: la base se crea con psycopg (entorno del panel).
    import psycopg
    with psycopg.connect(host='127.0.0.1', port=PUERTO, user=USUARIO, password=clave(),
                         dbname='postgres', autocommit=True) as conexion:
        existe = conexion.execute('SELECT 1 FROM pg_database WHERE datname = %s', (BASE,)).fetchone()
        if not existe:
            conexion.execute(f'CREATE DATABASE {BASE}')
    print(f'PostgreSQL de desarrollo activo en 127.0.0.1:{PUERTO} (base {BASE})')


def detener():
    if estado():
        _ejecutar('pg_ctl', '-D', str(DATOS), '-m', 'fast', '-w', 'stop')
    print('PostgreSQL de desarrollo detenido')


if __name__ == '__main__':
    accion = sys.argv[1] if len(sys.argv) > 1 else 'estado'
    if accion == 'iniciar':
        iniciar()
    elif accion == 'detener':
        detener()
    elif accion == 'estado':
        print('activo' if estado() else 'detenido')
    else:
        sys.exit(__doc__)
