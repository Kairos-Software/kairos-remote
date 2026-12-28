"""Arma los ZIP de Windows para publicar en Descargas de producción (entrada 035).

Usa los binarios del producto (presets vista-x86 y vista-x64, toolset v141_xp, Windows Vista SP2 a 11),
que sin opciones se conectan a kairosremote.grupokairosarg.com. Antes de correrlo: probar-todo.ps1 en
TODO OK (compila y verifica los binarios para Vista).

    python scripts/empaquetar_produccion.py [CARPETA_DE_SALIDA]

Deja, por arquitectura, KairosRemote-windows-<arq>.zip, su .sha256 y su .version. Por omisión los
escribe en %LOCALAPPDATA%\\KairosRemote\\publicar, fuera del repositorio. Se suben a
/proyectos-ks/kairos-remote/paquetes/ en la VPS (ver despliegue/README.md).
"""
import os
import re
import sys
from hashlib import sha256
from pathlib import Path
from zipfile import ZIP_DEFLATED, ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
BINARIOS = ('KairosRemote.exe', 'kairos_core.dll')
LEEME = '''Kairos Remote {version} para Windows ({arq})
=========================================

1. Extraer esta carpeta completa (KairosRemote.exe y kairos_core.dll juntos).
2. Abrir KairosRemote.exe. La primera vez se registra sola en el panel de soporte y muestra
   el ID de 9 cifras de este equipo.
3. Para recibir asistencia, compartir ese ID con el técnico. Nadie ve la pantalla hasta que
   se acepta la solicitud, y se puede terminar la sesión en cualquier momento.

Windows puede mostrar «Windows protegió su PC» porque la app todavía no tiene firma digital:
«Más información» y luego «Ejecutar de todos modos».

Funciona desde Windows Vista SP2 hasta Windows 11. Soporte: kairosremote.grupokairosarg.com
'''


def version():
    texto = (ROOT / 'motor' / 'CMakeLists.txt').read_text(encoding='utf-8')
    return re.search(r'project\(KairosMotor VERSION ([0-9.]+)', texto).group(1)


def empaquetar(arq, salida: Path, ver: str):
    origen = ROOT / 'motor' / 'build' / f'vista-{arq}' / 'Release'
    for nombre in BINARIOS:
        if not (origen / nombre).is_file():
            sys.exit(f'Falta {origen / nombre}: compilar con scripts/probar-todo.ps1')
    destino = salida / f'KairosRemote-windows-{arq}.zip'
    temporal = destino.with_suffix('.tmp')
    with ZipFile(temporal, 'w', ZIP_DEFLATED) as zip_:
        for nombre in BINARIOS:
            zip_.write(origen / nombre, f'KairosRemote/{nombre}')
        info = ZipInfo('KairosRemote/LEEME.txt', date_time=(2026, 1, 1, 0, 0, 0))
        info.compress_type = ZIP_DEFLATED
        zip_.writestr(info, LEEME.format(version=ver, arq='64 bits' if arq == 'x64' else '32 bits')
                      .replace('\n', '\r\n').encode('utf-8'))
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
