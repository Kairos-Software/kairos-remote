"""Crea la base de desarrollo en el PostgreSQL instalado en esta PC (servicio de Windows).

Alternativa a pg_local.py para quien ya tiene PostgreSQL 17 o posterior. Lee el nombre, el usuario, la clave, el
servidor y el puerto de .env.desarrollo, y pide la contraseña del administrador de PostgreSQL, que
no se guarda. Se puede repetir: no borra nada y solo crea lo que falta.

    entorno\\Scripts\\python.exe scripts\\crear_base_local.py [--admin postgres]
"""
import argparse
import getpass
import os
import sys
from pathlib import Path

import psycopg
from psycopg import sql

BASE_DIR = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(BASE_DIR))
from proyecto.entorno import cargar  # noqa: E402

LOCALES = {'127.0.0.1', 'localhost', '::1'}


def main():
    p = argparse.ArgumentParser(description='Crea la base de desarrollo del panel.')
    p.add_argument('--admin', default='postgres', help='usuario administrador de PostgreSQL')
    admin = p.parse_args().admin

    cargar(BASE_DIR)
    if os.environ.get('KAIROS_ENTORNO', 'desarrollo') != 'desarrollo':
        sys.exit('Este script es solo para desarrollo (KAIROS_ENTORNO=desarrollo).')
    clave = os.environ.get('KAIROS_DB_CLAVE')
    if not clave:
        sys.exit('Falta KAIROS_DB_CLAVE en .env.desarrollo (ver .env.example).')
    base = os.environ.get('KAIROS_DB_NOMBRE', 'kairos_panel')
    usuario = os.environ.get('KAIROS_DB_USUARIO', 'kr_panel')
    host = os.environ.get('KAIROS_DB_HOST', '127.0.0.1')
    puerto = os.environ.get('KAIROS_DB_PUERTO', '5432')
    if host not in LOCALES:
        sys.exit(f'Este script solo trabaja en esta PC, no en {host}.')

    clave_admin = os.environ.get('PGPASSWORD') or getpass.getpass(
        f'Contraseña del usuario "{admin}" de PostgreSQL: ')
    try:
        conexion = psycopg.connect(host=host, port=puerto, user=admin, password=clave_admin,
                                   dbname='postgres', autocommit=True)
    except psycopg.OperationalError as error:
        sys.exit(f'No se pudo conectar a PostgreSQL en {host}:{puerto}. {error}')
    with conexion:
        if conexion.execute('SELECT 1 FROM pg_roles WHERE rolname = %s', (usuario,)).fetchone():
            print(f'El usuario {usuario} ya existe: no se modifica.')
        else:
            # CREATEDB: "manage.py test" necesita crear su base de pruebas.
            conexion.execute(sql.SQL('CREATE ROLE {} LOGIN CREATEDB PASSWORD {}').format(
                sql.Identifier(usuario), sql.Literal(clave)))
            print(f'Usuario {usuario} creado.')
        if conexion.execute('SELECT 1 FROM pg_database WHERE datname = %s', (base,)).fetchone():
            print(f'La base {base} ya existe: no se modifica.')
        else:
            # Mismo proveedor que pg_local.py, para que las búsquedas ignoren mayúsculas con acentos.
            conexion.execute(sql.SQL(
                "CREATE DATABASE {} OWNER {} TEMPLATE template0 ENCODING 'UTF8' LOCALE 'C' "
                "LOCALE_PROVIDER builtin BUILTIN_LOCALE 'C.UTF-8'").format(
                    sql.Identifier(base), sql.Identifier(usuario)))
            print(f'Base {base} creada.')
    try:
        psycopg.connect(host=host, port=puerto, user=usuario, password=clave, dbname=base).close()
    except psycopg.OperationalError as error:
        sys.exit(f'La clave de .env.desarrollo no sirve para {usuario}. {error}')
    print('Listo. Sigue: manage.py migrate')


if __name__ == '__main__':
    main()
