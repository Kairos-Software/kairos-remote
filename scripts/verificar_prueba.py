"""Pruebas HTTP de lectura con el panel local iniciado."""
import json
import unittest
from urllib.request import urlopen


class LocalPanelTests(unittest.TestCase):
    def fetch(self, path):
        with urlopen('http://127.0.0.1:8771' + path, timeout=5) as response:
            return response.read()

    def test_database(self):
        self.assertEqual(json.loads(self.fetch('/salud/'))['estado'], 'ok')

    def test_login(self):
        self.assertIn(b'Iniciar sesi', self.fetch('/equipos/'))

    def test_downloads(self):
        self.assertIn(b'Windows', self.fetch('/descargas/'))


if __name__ == '__main__':
    unittest.main()
