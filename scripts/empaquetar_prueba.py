"""Paquetes de desarrollo para esta PC. No publicarlos en producción."""
from hashlib import sha256
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED
from pg_local import CASA

ROOT = Path(__file__).resolve().parents[1]


def package(arch):
    folder = CASA / 'paquetes'
    folder.mkdir(exist_ok=True)
    path = folder / f'KairosRemote-prueba-{arch}.zip'
    launcher = (ROOT / 'scripts' / 'Probar Kairos Windows.cmd').read_text(encoding='ascii')
    launcher = launcher.replace('..\\motor\\build\\vista-x86\\Release', 'bin')
    with ZipFile(path.with_suffix('.tmp'), 'w', ZIP_DEFLATED) as archive:
        for name in ('KairosRemote.exe', 'kairos_core.dll'):
            archive.write(ROOT / 'motor/build' / ('vista-' + arch) / 'Release' / name, 'bin/' + name)
        archive.writestr('Iniciar.cmd', launcher.replace('\n', '\r\n'))
        archive.writestr('LEER.txt', 'Abrir Iniciar.cmd en la PC del panel local. No ejecutar directamente el EXE. Prueba sin sesiones remotas.')
    path.with_suffix('.tmp').replace(path)
    path.with_suffix('.sha256').write_text(sha256(path.read_bytes()).hexdigest())
    print(path.name)


if __name__ == '__main__':
    for platform in ('x86', 'x64'):
        package(platform)
