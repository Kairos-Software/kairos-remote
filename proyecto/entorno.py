"""Carga de variables de entorno desde archivos .env (sin bibliotecas externas).

Orden: primero `.env` (por ejemplo, solo KAIROS_ENTORNO=desarrollo) y después
`.env.<entorno>` (`.env.desarrollo`, `.env.produccion` o `.env.prueba`). Nunca pisa una
variable que ya exista en el sistema. Ninguno de estos archivos va al repositorio, salvo
`.env.example`, que es la plantilla sin secretos.
"""
import os
import re

CLAVE = re.compile(r'^[A-Z_][A-Z0-9_]*$')


def leer(ruta):
    """Devuelve {CLAVE: valor} de un archivo .env. Ignora líneas vacías, comentarios y basura."""
    datos = {}
    try:
        with open(ruta, encoding='utf-8') as archivo:
            lineas = archivo.read().splitlines()
    except OSError:
        return datos
    for linea in lineas:
        linea = linea.strip()
        if not linea or linea.startswith('#') or '=' not in linea:
            continue
        if linea.startswith('export '):
            linea = linea[7:].lstrip()
        clave, valor = linea.split('=', 1)
        clave, valor = clave.strip(), valor.strip()
        if not CLAVE.match(clave):
            continue
        if len(valor) >= 2 and valor[0] == valor[-1] and valor[0] in '"\'':
            valor = valor[1:-1]
        elif ' #' in valor:
            valor = valor.split(' #', 1)[0].rstrip()
        datos[clave] = valor
    return datos


def cargar(base):
    for clave, valor in leer(os.path.join(base, '.env')).items():
        os.environ.setdefault(clave, valor)
    entorno = os.environ.get('KAIROS_ENTORNO', 'desarrollo')
    if re.match(r'^[a-z]+$', entorno):
        for clave, valor in leer(os.path.join(base, f'.env.{entorno}')).items():
            os.environ.setdefault(clave, valor)
