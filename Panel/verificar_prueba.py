"""Comprobaciones de solo lectura con Probar Kairos Windows.cmd abierto."""
import json
import unittest
from urllib.error import HTTPError
from urllib.request import urlopen


class LocalPreviewTests(unittest.TestCase):
    def fetch(self, path):
        with urlopen('http://127.0.0.1:8771' + path, timeout=5) as response:
            return response.read()

    def test_database(self):
        self.assertEqual(json.loads(self.fetch('/salud/'))['estado'], 'ok')

    def test_menu(self):
        html = self.fetch('/App/index.html')
        for name in ('app.js', 'settings.js', 'symbols.js', 'codes.js', 'settings.css', 'viewport.css'):
            self.assertIn(name.encode(), html)
            self.assertTrue(self.fetch('/App/' + name))
        self.assertIn(b'<svg', self.fetch('/Diseno/Marca/Logo.svg'))

    def test_unknown_paths(self):
        for path in ('/App/not-present.js', '/Diseno/not-present.svg'):
            with self.assertRaises(HTTPError) as error:
                self.fetch(path)
            with error.exception as response:
                self.assertEqual(response.code, 404)


if __name__ == '__main__':
    unittest.main()
