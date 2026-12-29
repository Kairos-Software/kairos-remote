"""Vínculo de la instalación con una cuenta del panel. Solo credenciales de prueba."""
import secrets
from unittest.mock import patch

from django.contrib.auth.models import User
from django.test import override_settings
from django.utils import timezone

from dispositivos.models import Equipo, ServerConfig
from .test_api import Base


@override_settings(PASSWORD_HASHERS=['django.contrib.auth.hashers.MD5PasswordHasher'])
class LinkTests(Base):
    def setUp(self):
        self.token = secrets.token_hex(32)
        self.data = {'usuario': 'ana', 'clave': ' prueba-con-espacios '}
        self.user = User.objects.create_user('ana', password=self.data['clave'], first_name='Ana', last_name='Pérez')
        self.assertEqual(self.enroll(self.token).json()['cuenta'], '')
        self.equipment = Equipo.objects.get()

    def post(self, data=None, token=None, ip='127.0.0.1', path='vincular'):
        return self.client.post('/api/v1/' + path, self.data if data is None else data,
                                content_type='application/json', REMOTE_ADDR=ip,
                                HTTP_AUTHORIZATION='Bearer ' + (token or self.token))

    def test_link_heartbeat_reenroll_unlink(self):
        ServerConfig.objects.create(pk=1, interval_seconds=20)
        result = self.post()
        self.assertEqual(result.status_code, 200)
        self.assertEqual(result.json(), dict(codigo=self.equipment.codigo, intervalo=20,
                                             cuenta='ana', nombre='Ana Pérez'))
        self.assertEqual(result['Cache-Control'], 'no-store')
        self.assertEqual(self.heartbeat(self.token).json()['cuenta'], 'ana')
        self.assertEqual(self.enroll(self.token).json()['cuenta'], 'ana')
        self.assertEqual(self.post({}, path='desvincular').json(),
                         dict(codigo=self.equipment.codigo, intervalo=20, cuenta=''))
        self.assertEqual(self.heartbeat(self.token).json()['cuenta'], '')

    def test_account_deleted_or_without_name(self):
        User.objects.update(first_name='', last_name='')
        self.assertEqual(self.post().json()['nombre'], 'ana')
        self.user.delete()
        self.assertEqual(self.heartbeat(self.token).json()['cuenta'], '')

    def test_invalid_account(self):
        for data in [dict(self.data, clave='incorrecta'), dict(self.data, usuario='otra')]:
            result = self.post(data)
            self.assertEqual(result.status_code, 403)
            self.assertEqual(result.json(), {'error': 'credenciales'})
        User.objects.update(is_active=False)
        self.assertEqual(self.post().status_code, 403)
        self.assertIsNone(Equipo.objects.get().sesion_cuenta_id)

    def test_body(self):
        for data in ('{', '[]', '{}', b'\xff', {'usuario': 'ana'}, dict(self.data, usuario='a'*151),
                     dict(self.data, clave='p'*129), dict(self.data, clave=False), dict(self.data, usuario=[]),
                     dict(self.data, usuario='a\x00'), dict(self.data, clave='\ud800'), dict(self.data, extra=1)):
            self.assertEqual(self.post(data).status_code, 400, repr(data))
        self.assertEqual(self.post(dict(usuario='a'*150, clave='p'*128)).status_code, 403)

    def test_unlink_invalid_or_empty_body(self):
        self.post()
        self.assertEqual(self.post('{', path='desvincular').status_code, 400)
        self.assertEqual(self.heartbeat(self.token).json()['cuenta'], 'ana')
        self.assertEqual(self.post(b'', path='desvincular').json()['cuenta'], '')

    def test_token_and_disabled_device(self):
        for path in ('vincular', 'desvincular'):
            self.assertEqual(self.client.get('/api/v1/' + path).status_code, 405)
            for token in ('mal', secrets.token_hex(32)):
                self.assertEqual(self.post(token=token, path=path).status_code, 401)
        Equipo.objects.update(baja=timezone.now())
        self.assertEqual(self.post().status_code, 403)
        self.assertEqual(self.post(path='desvincular').status_code, 403)

    @patch('dispositivos.servicios.time.time', return_value=1800000123)
    def test_limit_per_device(self, clock):
        for i in range(10):
            self.assertEqual(self.post(dict(self.data, clave='mal'), ip=f'192.0.2.{i}').status_code, 403)
        self.assertEqual(self.post().status_code, 429)

        clock.return_value += 600
        self.assertEqual(self.post().status_code, 200)

    @patch('dispositivos.servicios.time.time', return_value=1800000123)
    def test_limit_per_ip(self, clock):
        for _ in range(10):
            token = secrets.token_hex(32)
            self.enroll(token)
            self.assertEqual(self.post(token=token).status_code, 200)
        self.assertEqual(self.post().status_code, 429)
