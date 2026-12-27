"""Servicio de desarrollo del panel, independiente de la aplicación Windows."""
import os
import sys
import webbrowser
from pathlib import Path
from threading import Timer

import pg_local

# El proyecto Django está en la raíz del repositorio (manage.py, proyecto/).
RAIZ = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(RAIZ))


def main():
    os.environ['KAIROS_ENTORNO'] = 'desarrollo'
    os.environ['DJANGO_SETTINGS_MODULE'] = 'proyecto.settings'
    import django
    from django.core.management import call_command
    pg_local.iniciar()
    django.setup()
    call_command('migrate', interactive=False)
    if '--abrir' in sys.argv:
        Timer(2, webbrowser.open, args=('http://127.0.0.1:8771/',)).start()
    call_command('runserver', '127.0.0.1:8771', use_reloader=False)


if __name__ == '__main__':
    main()
