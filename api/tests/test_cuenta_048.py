"""Entrada 048: iniciar sesión en la app no agrega el equipo; se agrega a pedido («Agregar este equipo»).
Usuarios, tokens y contraseñas solo de prueba."""
from django.contrib.auth.models import Permission, User
from django.test import TestCase, override_settings
from django.utils import timezone

from dispositivos.models import Equipo
from dispositivos.secretos import cipher
from dispositivos.servicios import hash_token


@override_settings(PASSWORD_HASHERS=['django.contrib.auth.hashers.MD5PasswordHasher'])
class AccountSplitTests(TestCase):
    token = 'ef' * 32

    @classmethod
    def setUpTestData(cls):
        cls.user = User.objects.create_user('ana', password='clave-de-prueba')
        cls.other = User.objects.create_user('beto')
        cls.user.user_permissions.add(*Permission.objects.filter(
            content_type__app_label='dispositivos', codename__in=['change_equipo', 'ver_contrasenas']))
        now = timezone.now()
        cls.source = Equipo.objects.create(codigo=123456789, nombre_equipo='Propio', ultima_senal=now,
                                           token_hash=hash_token(bytes.fromhex(cls.token)),
                                           remoto_cifrado=cipher().encrypt(b'propia-prueba'))
        # Otro equipo donde «ana» también inició sesión, pero que nunca agregó.
        cls.visited = Equipo.objects.create(codigo=234567891, nombre_equipo='Visitado', sesion_cuenta=cls.user,
                                            token_hash=b'v' * 32, remoto_cifrado=cipher().encrypt(b'ajena-prueba'))
        cls.added = Equipo.objects.create(codigo=345678912, nombre_equipo='Agregado', cuenta=cls.user,
                                          token_hash=b'a' * 32)

    def post(self, path, data):
        return self.client.post('/api/v1/' + path, data, content_type='application/json',
                                HTTP_AUTHORIZATION='Bearer ' + self.token)

    def login(self):
        response = self.post('vincular', {'usuario': 'ana', 'clave': 'clave-de-prueba'})
        self.assertEqual(response.status_code, 200)
        self.assertEqual(response.json()['cuenta'], 'ana')

    def codes(self):
        response = self.post('equipos', {'version': 2, 'todos': False})
        self.assertEqual(response.status_code, 200)
        return [(d['codigo'], d['vinculado']) for d in response.json()['equipos']]

    def test_login_does_not_add_device(self):
        self.assertEqual(self.post('equipos', {}).status_code, 403)  # sin sesión
        self.login()
        self.source.refresh_from_db()
        self.assertEqual((self.source.sesion_cuenta, self.source.cuenta), (self.user, None))
        self.assertEqual(self.codes(), [(345678912, True)])  # ni el propio ni el visitado
        self.assertEqual(self.post('equipos', {}).json()['equipos'][0]['codigo'], 345678912)  # app 0.5.1

    def test_add_and_remove_own_device(self):
        self.login()
        response = self.post('equipos/vincular', {'codigo': 123456789, 'vincular': True})
        self.assertEqual((response.status_code, response.json()), (200, {'codigo': 123456789, 'vinculado': True}))
        self.assertEqual(self.codes(), [(123456789, True), (345678912, True)])  # en línea primero
        self.assertEqual(self.post('equipos/vincular', {'codigo': 123456789, 'vincular': False}).status_code, 200)
        self.source.refresh_from_db()
        self.assertEqual((self.source.sesion_cuenta, self.source.cuenta), (self.user, None))

    def test_heartbeat_reports_session_account(self):
        self.login()
        response = self.client.post('/api/v1/heartbeat', {}, content_type='application/json',
                                    HTTP_AUTHORIZATION='Bearer ' + self.token)
        self.assertEqual(response.json()['cuenta'], 'ana')
        self.assertEqual(self.client.post('/api/v1/desvincular', b'', content_type='application/json',
                                          HTTP_AUTHORIZATION='Bearer ' + self.token).json()['cuenta'], '')
        self.source.refresh_from_db()
        self.assertIsNone(self.source.sesion_cuenta)

    def test_passwords_only_own_or_added(self):
        self.login()
        own = self.post('equipos/clave', {'codigo': 123456789, 'accion': 'ver'})
        self.assertEqual((own.status_code, own.json()), (200, {'clave': 'propia-prueba'}))
        self.assertEqual(self.post('equipos/clave', {'codigo': 234567891, 'accion': 'ver'}).status_code, 404)
        self.assertEqual(self.post('equipos/clave', {'codigo': 345678912, 'accion': 'ver'}).status_code, 200)

    def test_admin_sees_everything_on_request(self):
        from django.contrib.auth.models import Group
        self.user.groups.add(Group.objects.get_or_create(name='Administrador')[0])
        self.login()
        self.assertEqual(self.codes(), [(345678912, True)])
        body = self.post('equipos', {'version': 2, 'todos': True}).json()
        self.assertTrue(body['administrador'])
        self.assertEqual({d['codigo'] for d in body['equipos']}, {123456789, 234567891, 345678912})
        self.assertEqual(self.post('equipos/clave', {'codigo': 234567891, 'accion': 'ver'}).status_code, 200)
