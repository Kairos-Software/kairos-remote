"""Entrada 047: la app consulta y descarga la última versión de Windows con su token. Paquetes de prueba."""
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory

from django.test import TestCase, override_settings

from dispositivos.models import Equipo
from dispositivos.servicios import hash_token


class UpdateTests(TestCase):
    token = 'ef' * 32
    info = '/api/v1/actualizacion'
    download = '/api/v1/actualizacion/descargar'

    @classmethod
    def setUpTestData(cls):
        cls.device = Equipo.objects.create(codigo=123456789, nombre_equipo='PC',
                                           token_hash=hash_token(bytes.fromhex(cls.token)))

    def post(self, path, data, token=None):
        return self.client.post(path, data, content_type='application/json',
                                HTTP_AUTHORIZATION='Bearer ' + (self.token if token is None else token))

    def test_version_y_descarga(self):
        with TemporaryDirectory() as d, override_settings(BASE_DIR=Path(d) / 'codigo', PRODUCCION=True):
            folder = Path(d) / 'paquetes'
            folder.mkdir()
            self.assertEqual(self.post(self.info, {'arquitectura': 'x64'}).json(), {'error': 'sin_paquete'})
            exe = folder / 'KairosRemote-windows-x64.exe'
            exe.write_bytes(b'exe-prueba')
            exe.with_suffix('.sha256').write_text(sha256(b'exe-prueba').hexdigest())
            self.assertEqual(self.post(self.info, {'arquitectura': 'x64'}).status_code, 404)  # sin .version
            exe.with_suffix('.version').write_text('0.5.9')
            body = self.post(self.info, {'arquitectura': 'x64'}).json()
            self.assertEqual(body, {'version': '0.5.9', 'sha256': sha256(b'exe-prueba').hexdigest(), 'tamano': 10})
            response = self.post(self.download, {'arquitectura': 'x64'})
            self.assertEqual((response.status_code, response.content), (200, b'exe-prueba'))
            self.assertEqual(response['X-Kairos-Sha256'], body['sha256'])
            exe.write_bytes(b'alterado')  # hash que no coincide: no se ofrece
            self.assertEqual(self.post(self.info, {'arquitectura': 'x64'}).status_code, 404)
            self.assertEqual(self.post(self.download, {'arquitectura': 'x64'}).status_code, 404)

    def test_invalidos(self):
        self.assertEqual(self.client.post(self.info).status_code, 401)
        self.assertEqual(self.post(self.info, {'arquitectura': 'x64'}, token='01' * 32).status_code, 401)
        for data in ({}, {'arquitectura': 'arm'}, {'arquitectura': 'x64', 'x': 1}, [], {'arquitectura': 64}):
            self.assertEqual(self.post(self.info, data).json(), {'error': 'json_invalido'}, data)
        self.assertEqual(self.client.get(self.info).status_code, 405)
        Equipo.objects.filter(pk=self.device.pk).update(baja='2026-01-01T00:00:00Z')
        self.assertEqual(self.post(self.info, {'arquitectura': 'x64'}).status_code, 403)

    def test_android_solo_apk_principal_con_hash_y_version(self):
        data = {'arquitectura': 'android'}
        with TemporaryDirectory() as d, override_settings(BASE_DIR=Path(d) / 'codigo', PRODUCCION=True):
            folder = Path(d) / 'paquetes'
            folder.mkdir()
            apk = folder / 'KairosRemote-android.apk'
            contenido = b'apk-de-prueba'
            digest = sha256(contenido).hexdigest()

            def ausente(path):
                r = self.post(path, data)
                self.assertEqual((r.status_code, r.json()), (404, {'error': 'sin_paquete'}))

            ausente(self.info)
            apk.write_bytes(contenido)
            ausente(self.download)
            apk.with_suffix('.sha256').write_text(digest)
            ausente(self.info)
            apk.with_suffix('.version').write_text('0.5.0')
            self.assertEqual(self.post(self.info, data).json(),
                             {'version': '0.5.0', 'sha256': digest, 'tamano': len(contenido)})
            r = self.post(self.download, data)
            self.assertEqual((r.status_code, r.content), (200, contenido))
            self.assertEqual((r['X-Kairos-Version'], r['X-Kairos-Sha256']), ('0.5.0', digest))
            self.assertEqual(r['Cache-Control'], 'no-store')
            apk.write_bytes(b'alterado')
            ausente(self.info)
            ausente(self.download)

    def test_android_token_arquitectura_y_limite_compartido(self):
        data = {'arquitectura': 'android'}
        self.assertEqual(self.post(self.download, data, token='ab' * 32).status_code, 401)
        for valor in ('android-control', '../android', ['android'], None):
            self.assertEqual(self.post(self.info, {'arquitectura': valor}).status_code, 400)
        with TemporaryDirectory() as d, override_settings(BASE_DIR=Path(d) / 'codigo', PRODUCCION=True):
            for _ in range(5):
                self.assertEqual(self.post(self.info, data).status_code, 404)
                self.assertEqual(self.post(self.download, data).status_code, 404)
            self.assertEqual(self.post(self.info, data).status_code, 429)
            self.assertEqual(self.post(self.download, {'arquitectura': 'x86'}).status_code, 429)
