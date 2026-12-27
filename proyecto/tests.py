"""Pruebas de la carga de variables de entorno desde archivos .env."""
import os
import subprocess
import sys
import tempfile
from pathlib import Path
from unittest import mock

from django.test import SimpleTestCase

from proyecto.entorno import cargar, leer

RAIZ = Path(__file__).resolve().parent.parent


class EntornoTests(SimpleTestCase):
    def test_leer(self):
        with tempfile.TemporaryDirectory() as d:
            ruta = Path(d) / '.env'
            ruta.write_text('# comentario\n\nKAIROS_A=uno\nexport KAIROS_B = "dos tres"\n'
                            "KAIROS_C='cuatro'\nKAIROS_D=cinco # nota\nminuscula=no\nSIN_IGUAL\n"
                            'KAIROS_E=a=b\n', encoding='utf-8')
            self.assertEqual(leer(ruta), {'KAIROS_A': 'uno', 'KAIROS_B': 'dos tres', 'KAIROS_C': 'cuatro',
                                          'KAIROS_D': 'cinco', 'KAIROS_E': 'a=b'})
            self.assertEqual(leer(Path(d) / 'no-existe'), {})

    def test_cargar_respeta_el_sistema(self):
        with tempfile.TemporaryDirectory() as d:
            (Path(d) / '.env').write_text('KAIROS_ENTORNO=prueba\nKAIROS_X=env\n', encoding='utf-8')
            (Path(d) / '.env.prueba').write_text('KAIROS_X=prueba\nKAIROS_Y=prueba\nKAIROS_Z=prueba\n',
                                                 encoding='utf-8')
            with mock.patch.dict(os.environ, {'KAIROS_Z': 'sistema'}, clear=False):
                for clave in ('KAIROS_ENTORNO', 'KAIROS_X', 'KAIROS_Y'):
                    os.environ.pop(clave, None)
                cargar(d)
                self.assertEqual(os.environ['KAIROS_ENTORNO'], 'prueba')
                self.assertEqual(os.environ['KAIROS_X'], 'env')       # .env antes que .env.prueba
                self.assertEqual(os.environ['KAIROS_Y'], 'prueba')
                self.assertEqual(os.environ['KAIROS_Z'], 'sistema')  # el sistema gana
            for clave in ('KAIROS_X', 'KAIROS_Y'):
                os.environ.pop(clave, None)


class SettingsTests(SimpleTestCase):
    """settings.py se evalúa una sola vez por proceso: cada caso lo carga en uno nuevo."""

    def _cargar(self, codigo='', **variables):
        limpio = {k: v for k, v in os.environ.items() if not k.startswith('KAIROS_')}
        limpio.update({'KAIROS_SECRET_KEY': 'x' * 60, 'KAIROS_DB_CLAVE': 'prueba', 'KAIROS_DB_PUERTO': '5432',
                       'PYTHONIOENCODING': 'utf-8', **variables})
        return subprocess.run([sys.executable, '-c', 'from proyecto import settings as s\n' + codigo],
                              cwd=RAIZ, env=limpio, capture_output=True, text=True, encoding='utf-8', timeout=30)

    def test_entorno_mal_escrito_no_arranca(self):
        r = self._cargar(KAIROS_ENTORNO='production')
        self.assertNotEqual(r.returncode, 0)
        self.assertIn('ImproperlyConfigured', r.stderr)

    def test_produccion_es_segura(self):
        r = self._cargar('print(s.DEBUG, s.SECURE_SSL_REDIRECT, s.SESSION_COOKIE_SECURE, s.ALLOWED_HOSTS, '
                         's.KAIROS["PROXIES_CONFIABLES"])',
                         KAIROS_ENTORNO='produccion', KAIROS_HOSTS='a.test, b.test',
                         KAIROS_PROXIES_CONFIABLES='127.0.0.1, ::1')
        self.assertEqual(r.stdout.strip(), "False True True ['a.test', 'b.test'] ['127.0.0.1', '::1']", r.stderr)
