"""Equipos de una cuenta. Usuarios, tokens y contraseñas solo de prueba."""
from unittest.mock import patch

from django.contrib.auth.models import Permission, User
from django.test import TestCase
from django.utils import timezone

from api.views import MAX_CUERPO
from dispositivos.models import Cliente, Equipo
from dispositivos.secretos import cipher
from dispositivos.servicios import hash_token


class AccountDevicesTests(TestCase):
    devices = '/api/v1/equipos'
    password = '/api/v1/equipos/clave'
    token = 'ab' * 32

    @classmethod
    def setUpTestData(cls):
        cls.user = User.objects.create_user('ana')
        cls.other = User.objects.create_user('otra')
        cls.source = Equipo.objects.create(codigo=123456789, cuenta=cls.user, sesion_cuenta=cls.user, nombre_equipo='Zeta',
                                           token_hash=hash_token(bytes.fromhex(cls.token)))
        cls.now = timezone.now()
        cls.target = Equipo.objects.create(
            codigo=960833734, cuenta=cls.user, nombre_equipo='Beta', token_hash=b'b'*32,
            cliente=Cliente.objects.create(apellido='Paz', nombre='Eva'), sistema='windows', alias='Caja',
            version_sistema='10.0', version_kairos='0.5.0', bateria=87, cargando=True,
            ultima_senal=cls.now - timezone.timedelta(seconds=8),
            en_linea_desde=cls.now - timezone.timedelta(seconds=12345))
        cls.read = {'codigo': cls.target.codigo, 'accion': 'ver'}
        cls.write = {'codigo': cls.target.codigo, 'accion': 'guardar', 'clave': ' prueba-ñ '}

    def grant(self, name):
        self.user.user_permissions.add(Permission.objects.get(content_type__app_label='dispositivos', codename=name))

    def post(self, data=None, path=None, token=None):
        return self.client.post(path or self.devices, {} if data is None else data, content_type='application/json',
                                HTTP_AUTHORIZATION='Bearer ' + (self.token if token is None else token))

    def assert_error(self, response, status, error):
        self.assertEqual(response.status_code, status)
        self.assertEqual(response.json(), {'error': error})
        self.assertEqual(response['Cache-Control'], 'no-store')

    def test_authentication(self):
        for path in (self.devices, self.password):
            self.assertEqual(self.client.get(path).status_code, 405)
            self.assertEqual(self.client.post(path).status_code, 401)
            for token in ('mal', '01'*32):
                self.assert_error(self.post(path=path, token=token), 401, 'token_invalido')
        for account, disabled, active in ((None, None, True), (self.user, self.now, True), (self.user, None, False)):
            Equipo.objects.filter(pk=self.source.pk).update(sesion_cuenta=account, baja=disabled)
            User.objects.filter(pk=self.user.pk).update(is_active=active)
            for path in (self.devices, self.password):
                self.assert_error(self.post(path=path), 403, 'sin_cuenta')

    def test_order_times_and_fields(self):
        Equipo.objects.filter(pk=self.target.pk).update(remoto_cifrado=cipher().encrypt(b'prueba'))
        for i, name, last in [(1, 'Alfa', self.now), (2, 'A', self.now - timezone.timedelta(days=1))]:
            Equipo.objects.create(cuenta=self.user, nombre_equipo=name, codigo=111111110+i,
                                  token_hash=bytes([i])*32, ultima_senal=last, en_linea_desde=last)
        Equipo.objects.create(codigo=333333333, cuenta=self.other, token_hash=b'c'*32)
        Equipo.objects.create(codigo=444444444, cuenta=self.user, baja=self.now, token_hash=b'd'*32)
        with patch('api.views.timezone.now', return_value=self.now):
            response = self.post()
        self.assertEqual(response.status_code, 200)
        self.assertEqual(response['Cache-Control'], 'no-store')
        rows = response.json()['equipos']
        self.assertEqual([row['nombre'] for row in rows], ['Alfa', 'Beta', 'A', 'Zeta'])
        self.assertEqual(rows[1], dict(codigo=960833734, nombre='Beta', alias='Caja', sistema='windows',
                         version_sistema='10.0', cliente='Paz, Eva', en_linea=True, en_linea_segundos=12345,
                         ultima_senal_segundos=8, bateria=87, cargando=True, tiene_clave=True, version_kairos='0.5.0'))
        self.assertEqual(rows[0]['en_linea_segundos'], 0)
        self.assertFalse(rows[2]['en_linea'])
        self.assertIsNone(rows[2]['en_linea_segundos'])
        self.assertEqual(rows[2]['ultima_senal_segundos'], 86400)
        self.assertIsNone(rows[3]['ultima_senal_segundos'])
        self.assertEqual(rows[3]['cliente'], '')
        self.assertFalse(rows[3]['tiene_clave'])
        self.assertIsNone(rows[3]['bateria'])
        self.assertIsNone(rows[3]['cargando'])

    def test_limit_includes_requester(self):
        Equipo.objects.bulk_create([Equipo(cuenta=self.user, codigo=500000000+i, nombre_equipo=f'A{i:03}',
                                          token_hash=i.to_bytes(32, 'big')) for i in range(501)])
        rows = self.post().json()['equipos']
        self.assertEqual(len(rows), 500)
        self.assertEqual([rows[0]['nombre'], rows[-1]['nombre']], ['Beta', 'Zeta'])

    def test_other_unknown_and_disabled(self):
        self.grant('ver_contrasenas')
        self.grant('change_equipo')
        for account, disabled in ((self.other, None), (self.user, self.now), (None, None)):
            Equipo.objects.filter(pk=self.target.pk).update(cuenta=account, baja=disabled)
            for data in (self.read, self.write, dict(self.read, codigo=111222333)):
                self.assert_error(self.post(data, self.password), 404, 'equipo_desconocido')
        self.target.refresh_from_db()
        self.assertFalse(self.target.remoto_cifrado)

    def test_separate_permissions_encryption_and_audit(self):
        for data in (self.read, self.write):
            self.assert_error(self.post(data, self.password), 403, 'sin_permiso')
        self.grant('change_equipo')
        with self.assertLogs('dispositivos.auditoria', 'WARNING') as log:
            result = self.post(self.write, self.password)
            self.assertEqual(result.status_code, 200)
            self.assertEqual(result.json(), {})
            self.target.refresh_from_db()
            encrypted = bytes(self.target.remoto_cifrado)
            self.assertNotIn(self.write['clave'].encode(), encrypted)
            self.assertEqual(cipher().decrypt(encrypted).decode(), self.write['clave'])
            self.assert_error(self.post(self.read, self.password), 403, 'sin_permiso')
            self.grant('ver_contrasenas')
            result = self.post(self.read, self.password)
            self.assertEqual(result.json(), {'clave': self.write['clave']})
            self.assertEqual(result['Cache-Control'], 'no-store')
            self.assertEqual(self.post(dict(self.write, clave=''), self.password).json(), {})
            self.assertEqual(self.post(self.read, self.password).json(), {'clave': ''})
        self.assertEqual(len(log.output), 4)
        for message in log.output:
            self.assertIn('ana', message)
            self.assertIn(str(self.target.codigo), message)
            self.assertNotIn(self.write['clave'], message)
        self.target.refresh_from_db()
        self.assertFalse(self.target.remoto_cifrado)

    def test_own_device_and_password_length_boundary(self):
        self.grant('change_equipo')
        self.grant('ver_contrasenas')
        value = 'ñ' * 128
        with self.assertLogs('dispositivos.auditoria', 'WARNING'):
            saved = self.post(dict(self.write, codigo=self.source.codigo, clave=value), self.password)
            self.assertEqual(saved.json(), {})
            result = self.post(dict(self.read, codigo=self.source.codigo), self.password)
            self.assertEqual(result.json(), {'clave': value})
        self.assertTrue(self.post().json()['equipos'][-1]['tiene_clave'])

    def test_read_only_and_corrupt_secret(self):
        self.grant('ver_contrasenas')
        Equipo.objects.filter(pk=self.target.pk).update(remoto_cifrado=b'invalido')
        self.assert_error(self.post(self.write, self.password), 403, 'sin_permiso')
        self.assert_error(self.post(self.read, self.password), 503, 'no_disponible')

    def test_invalid_bodies(self):
        for path in (self.devices, self.password):
            for data in (b'', b'\xff', '{', '[]', {'extra': True}):
                self.assert_error(self.post(data, path), 400, 'json_invalido')
            self.assert_error(self.post(b'x' * (MAX_CUERPO + 1), path), 413, 'cuerpo_demasiado_grande')
        for data in ({}, dict(self.read, accion='otra'), dict(self.read, codigo=True),
                     dict(self.read, codigo='960833734'), dict(self.read, codigo=123), dict(self.read, clave=''),
                     dict(self.read, accion='guardar'), dict(self.write, clave=1), dict(self.write, clave='\x00'),
                     dict(self.write, clave='\ud800'), dict(self.write, clave='x'*129)):
            self.assert_error(self.post(data, self.password), 400, 'json_invalido')

    @patch('dispositivos.servicios.time.time', return_value=1800000000)
    def test_shared_rate_limit(self, clock):
        for _ in range(30):
            self.assertEqual(self.post().status_code, 200)
        self.assert_error(self.post(self.read, self.password), 429, 'demasiadas_solicitudes')
        self.assertEqual(self.post().status_code, 429)
        clock.return_value += 60
        self.assertEqual(self.post().status_code, 200)


class ProvenPasswordTests(AccountDevicesTests):
    """Entrada 058: la app técnica guarda la contraseña con la que acaba de entrar a un equipo ajeno a su cuenta."""

    def test_guarda_solo_con_una_sesion_aceptada_con_contrasena(self):
        import uuid
        from relay.models import Sesion
        ajeno = Equipo.objects.create(codigo=777000111, cuenta=self.other, nombre_equipo='Ajeno', token_hash=b'c' * 32)
        escribir = {'codigo': ajeno.codigo, 'accion': 'guardar', 'clave': 'Clave-probada-1'}
        self.assert_error(self.post(escribir, self.password), 404, 'equipo_desconocido')  # sin sesión probada
        ahora = timezone.now()
        base = dict(tecnico=self.source, receptor=ajeno, codigo_destino=ajeno.codigo, permisos_pedidos=3,
                    solicitada=ahora, estado='activa')
        Sesion.objects.create(id=uuid.uuid4(), aceptada=ahora, con_contrasena=False, **base)
        self.assert_error(self.post(escribir, self.password), 404, 'equipo_desconocido')  # aceptada sin contraseña
        Sesion.objects.create(id=uuid.uuid4(), aceptada=ahora - timezone.timedelta(hours=13), con_contrasena=True, **base)
        self.assert_error(self.post(escribir, self.password), 404, 'equipo_desconocido')  # vieja
        Sesion.objects.create(id=uuid.uuid4(), aceptada=ahora, con_contrasena=True, **base)
        self.assertEqual(self.post(escribir, self.password).status_code, 200)  # sin permiso de cambiar equipos
        ajeno.refresh_from_db()
        self.assertEqual(cipher().decrypt(bytes(ajeno.remoto_cifrado)).decode(), 'Clave-probada-1')
        # Probar la contraseña no permite verla ni borrarla.
        self.assert_error(self.post({'codigo': ajeno.codigo, 'accion': 'ver'}, self.password), 404, 'equipo_desconocido')
        self.assert_error(self.post(dict(escribir, clave=''), self.password), 404, 'equipo_desconocido')
