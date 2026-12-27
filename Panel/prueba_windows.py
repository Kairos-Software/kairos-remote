"""Prueba local interactiva. Arranca y cierra solo el servidor HTTP que crea."""
import os
from pathlib import Path
import subprocess
import sys
import threading
import webbrowser
from socketserver import ThreadingMixIn
from wsgiref.simple_server import WSGIServer, make_server

import pg_local

os.environ['KAIROS_ENTORNO'] = 'desarrollo'
os.environ['DJANGO_SETTINGS_MODULE'] = 'kairos_panel.settings'


class ServidorLocal(ThreadingMixIn, WSGIServer):
    # Una conexión de navegador en espera no debe bloquear la señal del cliente.
    daemon_threads = True
    allow_reuse_address = False


def main():
    root = Path(__file__).resolve().parents[1]
    binary = root / 'Motor/build/vista-x86/Release'
    if not (binary / 'KairosRemote.exe').exists():
        sys.exit('Falta compilar vista-x86. Ver Windows/README.md.')
    pg_local.iniciar()
    from django.core.management import call_command
    from django.contrib.staticfiles.handlers import StaticFilesHandler
    from kairos_panel.wsgi import application

    call_command('migrate', interactive=False, verbosity=0)
    # Solo se sirven los recursos públicos explícitos de la demo.
    from django.views.static import serve
    from django.core.handlers.wsgi import WSGIRequest
    assets = {'/App/' + name for name in (
        'index.html', 'settings.css', 'viewport.css', 'symbols.js', 'codes.js', 'app.js', 'settings.js'
    )} | {'/Diseno/Marca/Logo.svg', '/Diseno/Marca/Icono.ico'}
    panel = StaticFilesHandler(application)

    def local(environ, respond):
        path = environ['PATH_INFO']
        if path not in assets:
            return panel(environ, respond)
        response = serve(WSGIRequest(environ), path[1:], document_root=root)
        respond(str(response.status_code) + ' ' + response.reason_phrase, list(response.items()))
        return response

    # Puerto fijo para conservar preferencias. Si está ocupado no se lanza el cliente.
    with make_server('127.0.0.1', 8771, local, server_class=ServidorLocal) as http:
        url = 'http://127.0.0.1:' + str(http.server_port)
        threading.Thread(target=http.serve_forever, daemon=True).start()
        print('Panel local:', url, flush=True)
        print('La prueba termina al cerrar Kairos Remote. Sin acceso a la VPS.', flush=True)
        try:
            if '--panel' in sys.argv:
                webbrowser.open(url + '/')
            return subprocess.call([str(binary / 'KairosRemote.exe'), '--demo-local', '--panel', url,
                                    '--datos', str(pg_local.CASA / 'prueba-interactiva')], cwd=binary)
        finally:
            http.shutdown()


if __name__ == '__main__':
    sys.exit(main())
