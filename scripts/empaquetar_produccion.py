"""Arma los ejecutables de Windows para publicar en Descargas de producción (entrada 039).

Usa los binarios del producto (presets vista-x86 y vista-x64, toolset v141_xp, Windows Vista SP2 a 11),
que sin opciones se conectan a kairosremote.grupokairosarg.com. Antes de correrlo: probar-todo.ps1 en
TODO OK (compila y verifica los binarios para Vista).

    python scripts/empaquetar_produccion.py [CARPETA_DE_SALIDA]

Deja, por arquitectura, KairosRemote-windows-<arq>.exe, su .sha256 y su .version. Por omisión los
escribe en %LOCALAPPDATA%\\KairosRemote\\publicar, fuera del repositorio. Se suben a
/proyectos-ks/kairos-remote/paquetes/ en la VPS (ver despliegue/README.md).
"""
import os
import re
import sys
from hashlib import sha256
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def version():
    texto = (ROOT / 'motor' / 'CMakeLists.txt').read_text(encoding='utf-8')
    return re.search(r'project\(KairosMotor VERSION ([0-9.]+)', texto).group(1)


def empaquetar(arq, salida: Path, ver: str):
    origen = ROOT / 'motor' / 'build' / f'vista-{arq}' / 'Release'
    ejecutable = origen / 'KairosRemote.exe'
    if not ejecutable.is_file():
        sys.exit(f'Falta {ejecutable}. Compilar el preset vista-{arq}.')
    datos = ejecutable.read_bytes()
    pe = int.from_bytes(datos[60:64], 'little')
    maquina = int.from_bytes(datos[pe + 4:pe + 6], 'little')
    if (datos[:2] != b'MZ' or datos[pe:pe + 4] != b'PE\0\0'
            or maquina != {'x86': 0x14C, 'x64': 0x8664}[arq]
            or b'kairos_core.dll' in datos.lower() or (ver + '\0').encode('utf-16le') not in datos):
        sys.exit(f'{ejecutable} no corresponde a la versión portable {ver}.')
    destino = salida / f'KairosRemote-windows-{arq}.exe'
    temporal = destino.with_suffix('.tmp')
    temporal.write_bytes(datos)
    temporal.replace(destino)
    digest = sha256(destino.read_bytes()).hexdigest()
    destino.with_suffix('.sha256').write_text(digest + '\n', encoding='ascii')
    destino.with_suffix('.version').write_text(ver + '\n', encoding='ascii')
    print(f'{destino.name}  {destino.stat().st_size} bytes  sha256 {digest}')


if __name__ == '__main__':
    salida = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(os.environ['LOCALAPPDATA']) / 'KairosRemote' / 'publicar'
    salida.mkdir(parents=True, exist_ok=True)
    ver = version()
    for arq in ('x86', 'x64'):
        empaquetar(arq, salida, ver)
