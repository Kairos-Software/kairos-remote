"""Simula una instalación de Kairos Remote contra el panel (solo para pruebas).

Hace lo mismo que hará la aplicación real en su primer arranque: genera su token, se da de alta
(POST /api/v1/enroll) con el inventario de esta PC y envía señales periódicas
(POST /api/v1/heartbeat). El token se guarda en %LOCALAPPDATA%\\KairosRemote\\simulador\\, nunca
en el repositorio.

    python simular_dispositivo.py [--url http://127.0.0.1:8770] [--nombre PRUEBA-01] [--senales 3]
"""
import argparse
import json
import os
import platform
import secrets
import socket
import struct
import time
import urllib.error
import urllib.request
from pathlib import Path


def pedir(url, token, datos, clave_alta=''):
    cabeceras = {'Authorization': f'Bearer {token}', 'Content-Type': 'application/json'}
    if clave_alta:
        cabeceras['X-Kairos-Alta'] = clave_alta
    solicitud = urllib.request.Request(url, data=json.dumps(datos).encode(), headers=cabeceras, method='POST')
    try:
        with urllib.request.urlopen(solicitud, timeout=10) as r:
            return r.status, json.loads(r.read())
    except urllib.error.HTTPError as e:
        return e.code, json.loads(e.read() or b'{}')


def main():
    p = argparse.ArgumentParser()
    p.add_argument('--url', default='http://127.0.0.1:8770')
    p.add_argument('--nombre', default=socket.gethostname()[:128])
    p.add_argument('--perfil', default='predeterminado', help='permite simular varios equipos')
    p.add_argument('--senales', type=int, default=3)
    p.add_argument('--clave-alta', default=os.environ.get('KAIROS_CLAVE_ALTA', ''))
    a = p.parse_args()

    carpeta = Path(os.environ.get('LOCALAPPDATA', '.')) / 'KairosRemote' / 'simulador'
    carpeta.mkdir(parents=True, exist_ok=True)
    archivo = carpeta / f'{a.perfil}.token'
    if not archivo.exists():
        archivo.write_text(secrets.token_hex(32), encoding='ascii')
    token = archivo.read_text(encoding='ascii').strip()

    inventario = {
        'nombre_equipo': a.nombre,
        'sistema': 'windows' if platform.system() == 'Windows' else 'android',
        'version_sistema': f'{platform.system()} {platform.release()} ({platform.version()})'[:128],
        'arquitectura': 'x64' if struct.calcsize('P') == 8 else 'x86',
        'version_kairos': 'simulador',
    }
    estado, respuesta = pedir(f'{a.url}/api/v1/enroll', token, inventario, a.clave_alta)
    print('alta:', estado, respuesta)
    if estado not in (200, 201):
        raise SystemExit(1)
    for i in range(a.senales):
        time.sleep(1 if i else 0)
        print('señal:', *pedir(f'{a.url}/api/v1/heartbeat', token, {'version_kairos': 'simulador'}))


if __name__ == '__main__':
    main()
