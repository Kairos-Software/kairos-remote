import os
from hashlib import sha256
from pathlib import Path
from tempfile import TemporaryDirectory
from django.contrib.auth.models import User
from django.test import TestCase, override_settings
from api.tests.test_api import Base
from dispositivos.models import ServerConfig, Cliente, Equipo
import secrets


class InventoryTests(Base):
    def test_technical_fields(self):
        key = secrets.token_hex(32)
        self.assertEqual(self.enroll(key, {'procesador': 'CPU', 'memoria': '8192 MiB'}).status_code, 201)
        self.assertEqual(Equipo.objects.get().procesador, 'CPU')
        self.assertEqual(self.heartbeat(key, {'memoria': 'x'*33}).status_code, 400)
        self.assertEqual(self.heartbeat(key, {'procesador': 1}).status_code, 400)
        ServerConfig.objects.create(pk=1, interval_seconds=20)
        self.assertEqual(self.heartbeat(key).json()['intervalo'], 20)
        self.assertEqual(Equipo.objects.get().memoria, '8192 MiB')


class ManagementTests(TestCase):
    def test_permissions(self):
        self.client.force_login(User.objects.create_user('test'))
        for page in ('configuracion', 'versiones', 'clientes'):
            self.assertEqual(self.client.get('/'+page+'/').status_code, 403)

    def test_admin(self):
        self.client.force_login(User.objects.create_superuser('manager'))
        for page in ('configuracion', 'versiones', 'clientes', 'descargas'):
            self.assertEqual(self.client.get('/'+page+'/').status_code, 200)
        self.client.post('/clientes/', {'nombre':'Cliente de prueba'})
        self.assertEqual(Cliente.objects.count(), 1)
        self.client.post('/configuracion/', {'interval_seconds': 20})
        self.assertEqual(ServerConfig.interval(), 20)
        self.client.post('/configuracion/', {'interval_seconds': 1})
        self.assertEqual(ServerConfig.interval(), 20)

    def test_download(self):
        self.assertEqual(self.client.get('/descargas/').status_code, 200)
        url = '/descargas/x86/'
        self.assertEqual(self.client.get(url).status_code, 403)
        ServerConfig.objects.create(pk=1,downloads_enabled=True)
        with TemporaryDirectory() as d, override_settings(CASA_LOCAL=Path(d),PRODUCCION=False):
            path = Path(d)/'paquetes'/'KairosRemote-prueba-x86.zip'
            path.parent.mkdir()
            path.write_bytes(b'example')
            path.with_suffix('.sha256').write_text(sha256(b'example').hexdigest())
            self.assertEqual(self.client.get(url).content,b'example')
            path.write_bytes(b'wrong')
            self.assertEqual(self.client.get(url).status_code,404)
            self.assertEqual(self.client.get('/descargas/unknown/').status_code,404)


class ProduccionDescargasTests(TestCase):
    """Producción sirve los EXE o ZIP de producción; nunca los de laboratorio, que apuntan a la PC local."""

    def test_portable_preferido_y_hash_obligatorio(self):
        ServerConfig.objects.create(pk=1, downloads_enabled=True)
        with TemporaryDirectory() as d, override_settings(BASE_DIR=Path(d) / 'codigo', PRODUCCION=True):
            folder = Path(d) / 'paquetes'
            folder.mkdir()
            for arch in ['x86', 'x64']:
                path = folder / f'KairosRemote-windows-{arch}.exe'
                path.with_suffix('.zip').write_bytes(b'zip')
                path.write_bytes(b'portable')
                path.with_suffix('.version').write_text('0.3.0')
                url = '/descargas/' + arch + '/'
                self.assertEqual(self.client.get(url).status_code, 404)
                path.with_suffix('.sha256').write_text(sha256(b'portable').hexdigest())
                response = self.client.get(url)
                self.assertEqual(response.content, b'portable')
                self.assertIn(path.name, response['Content-Disposition'])
                self.assertEqual(response['Content-Type'], 'application/octet-stream')
                page = self.client.get('/descargas/')
                # Entrada 043: cada versión de Windows (32 y 64 bits) informa Windows 7 SP1 o posterior.
                tarjetas = page.content.decode().count('<small class="suave">Windows 7 SP1 o posterior</small>')
                self.assertEqual(tarjetas, 2)  # las dos tarjetas, 32 y 64 bits, aunque falte un paquete
                self.assertNotContains(page, 'Vista')
                for text in ['Descargar EXE', 'Versión 0.3.0', 'se ejecuta sin instalar', 'TLS 1.3',
                             'De PC a Android', 'De Android a PC', 'De PC a PC', 'VP8']:
                    self.assertContains(page, text)
                # Entrada 054: fecha y hora de publicación del paquete, en la hora de Argentina.
                os.utime(path, (1798761600, 1798761600))  # 2027-01-01 00:00 UTC
                self.assertContains(self.client.get('/descargas/'), 'Actualizada el 31/12/2026 a las 21:00')
                path.write_bytes(b'alterado')
                self.assertEqual(self.client.get(url).status_code, 404)

    def test_solo_paquetes_de_produccion(self):
        ServerConfig.objects.create(pk=1, downloads_enabled=True)
        with TemporaryDirectory() as d, override_settings(BASE_DIR=Path(d) / 'codigo', PRODUCCION=True):
            carpeta = Path(d) / 'paquetes'
            carpeta.mkdir()
            laboratorio = carpeta / 'KairosRemote-prueba-x86.zip'
            laboratorio.write_bytes(b'lab')
            laboratorio.with_suffix('.sha256').write_text(sha256(b'lab').hexdigest())
            self.assertEqual(self.client.get('/descargas/x86/').status_code, 404)
            prod = carpeta / 'KairosRemote-windows-x86.zip'
            prod.write_bytes(b'prod')
            prod.with_suffix('.sha256').write_text(sha256(b'prod').hexdigest() + '\n')
            prod.with_suffix('.version').write_text('0.1.0')
            r = self.client.get('/descargas/x86/')
            self.assertEqual(r.content, b'prod')
            self.assertIn('KairosRemote-windows-x86.zip', r['Content-Disposition'])
            pagina = self.client.get('/descargas/')
            self.assertContains(pagina, 'Versión 0.1.0')
            self.assertContains(pagina, 'Windows 7 SP1 o posterior')
            self.assertNotContains(pagina, 'Vista')
            self.assertContains(pagina, 'KairosRemote.exe')
            prod.with_suffix('.version').write_text('../../etc')  # versión rara: no se muestra
            self.assertNotContains(self.client.get('/descargas/'), 'Versión ../')
            self.assertEqual(self.client.get('/descargas/x64/').status_code, 404)  # sin paquete


class DraftTests(TestCase):
    def test_drafts(self):
        from io import BytesIO
        from zipfile import ZipFile
        from django.core.files.uploadedfile import SimpleUploadedFile
        from django.urls import reverse
        from dispositivos.models import ReleaseDraft
        url = reverse('versions')
        self.client.force_login(User.objects.create_user('lector'))
        self.assertEqual(self.client.post(url).status_code, 403)
        self.client.force_login(User.objects.create_superuser('autor'))
        def upload(data, version='1.0.0'):
            return self.client.post(url, dict(version=version, arch='x86',
                package=SimpleUploadedFile('test.zip', data)))
        self.assertContains(upload(b'error'), 'ZIP no es válido')
        buf = BytesIO()
        with ZipFile(buf, 'w') as z:
            for name in ['bin/KairosRemote.exe', 'bin/kairos_core.dll']:
                z.writestr(name, b'prueba')
        self.assertEqual(upload(buf.getvalue(), '../').status_code, 200)
        self.assertEqual(upload(buf.getvalue()).status_code, 302)
        self.assertContains(upload(buf.getvalue()), 'ya existe')
        self.assertEqual(ReleaseDraft.objects.count(), 1)


class AndroidTests(TestCase):
    def test_download(self):
        self.client.force_login(User.objects.create_superuser('movil'))
        with TemporaryDirectory() as d, override_settings(CASA_LOCAL=Path(d), PRODUCCION=False):
            path = Path(d)/'paquetes'/'KairosRemote-android.apk'
            path.parent.mkdir()
            path.write_bytes(b'apk')
            path.with_suffix('.sha256').write_text(sha256(b'apk').hexdigest())
            self.assertEqual(self.client.get('/descargas/android/').content,b'apk')
            path.write_bytes(b'bad')
            self.assertEqual(self.client.get('/descargas/android/').status_code,404)
            # Entrada 040: el complemento de control se ofrece aparte, con su propio hash.
            control = Path(d)/'paquetes'/'KairosRemote-control-android.apk'
            self.assertEqual(self.client.get('/descargas/android-control/').status_code, 404)
            control.write_bytes(b'ctl')
            control.with_suffix('.sha256').write_text(sha256(b'ctl').hexdigest())
            respuesta = self.client.get('/descargas/android-control/')
            self.assertEqual((respuesta.content, respuesta['Content-Disposition']),
                             (b'ctl', 'attachment; filename="KairosRemote-control-android.apk"'))
            self.assertContains(self.client.get('/descargas/'), 'Control de Android')
            self.assertEqual(self.client.get('/descargas/android-otro/').status_code, 404)
            for url in ['/admin/auth/user/', '/admin/auth/group/']:
                self.assertEqual(self.client.get(url).status_code, 404)  # sin administrador de Django
