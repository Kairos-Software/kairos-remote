"""Pruebas de la carga de variables de entorno desde archivos .env."""
import os
import tempfile
from pathlib import Path
from unittest import mock

from django.test import SimpleTestCase

from proyecto.entorno import cargar, leer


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
