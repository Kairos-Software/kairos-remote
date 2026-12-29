"""Entrada 044: lista de equipos versión 2 (todos para el personal del panel) y vincular desde la app.
Usuarios, tokens y contraseñas solo de prueba."""
from django.contrib.auth.models import Permission, User
from django.test import TestCase
from django.utils import timezone

from dispositivos.models import Equipo
from dispositivos.secretos import cipher
from dispositivos.servicios import hash_token


class DevicesV2Tests(TestCase):
    devices = '/api/v1/equipos'
    link = '/api/v1/equipos/vincular'
    password = '/api/v1/equipos/clave'
    token = 'cd' * 32
    v1_fields = {'codigo', 'nombre', 'alias', 'sistema', 'version_sistema', 'cliente', 'en_linea',
                 'en_linea_segundos', 'ultima_senal_segundos', 'bateria', 'cargando', 'tiene_clave', 'version_kairos'}

    @classmethod
    def setUpTestData(cls):
        cls.user = User.objects.create_user('ana')
        cls.other = User.objects.create_user('beto')
        now = timezone.now()
        cls.source = Equipo.objects.create(codigo=123456789, cuenta=cls.user, sesion_cuenta=cls.user, nombre_equipo='Zeta',
                                           token_hash=hash_token(bytes.fromhex(cls.token)), ultima_senal=now)
        cls.foreign = Equipo.objects.create(codigo=234567891, cuenta=cls.other, nombre_equipo='Alfa',
                                            token_hash=b'f' * 32, ultima_senal=now,
                                            remoto_cifrado=cipher().encrypt(b'clave-prueba'))
        cls.free = Equipo.objects.create(codigo=345678912, nombre_equipo='Beta', token_hash=b'l' * 32)
        cls.gone = Equipo.objects.create(codigo=456789123, nombre_equipo='Baja', token_hash=b'g' * 32, baja=now)

    def grant(self, *names):
        for name in names:
            self.user.user_permissions.add(
                Permission.objects.get(content_type__app_label='dispositivos', codename=name))

    def post(self, path, data):
        return self.client.post(path, data, content_type='application/json',
                                HTTP_AUTHORIZATION='Bearer ' + self.token)

    def test_version_1_unchanged(self):
        self.grant('view_equipo')  # con permiso igual: {} no cambia de formato ni de alcance
        body = self.post(self.devices, {}).json()
        self.assertEqual(set(body), {'equipos'})
        self.assertEqual([d['codigo'] for d in body['equipos']], [123456789])
        self.assertEqual(set(body['equipos'][0]), self.v1_fields)

    def admin(self):
        from django.contrib.auth.models import Group
        self.user.groups.add(Group.objects.get_or_create(name='Administrador')[0])

    def test_version_2_scope(self):
        body = self.post(self.devices, {'version': 2}).json()
        self.assertEqual(set(body), {'version', 'equipos'})  # formato que espera la app 0.5.2
        body = self.post(self.devices, {'version': 2, 'todos': False}).json()
        self.assertEqual((body['version'], body['administrador']), (2, False))
        self.assertEqual([d['codigo'] for d in body['equipos']], [123456789])  # solo los suyos
        self.assertEqual(set(body['equipos'][0]), self.v1_fields | {'vinculado', 'cuenta'})
        # Entrada 045: un técnico con permiso de ver equipos sigue viendo solo los suyos, aunque pida todos.
        self.grant('view_equipo', 'change_equipo')
        body = self.post(self.devices, {'version': 2, 'todos': True}).json()
        self.assertEqual(([d['codigo'] for d in body['equipos']], body['administrador']), ([123456789], False))
        self.admin()
        self.assertEqual([d['codigo'] for d in self.post(self.devices, {'version': 2}).json()['equipos']],
                         [123456789])  # el administrador, si no lo pide, también ve los suyos
        body = self.post(self.devices, {'version': 2, 'todos': True}).json()
        self.assertTrue(body['administrador'])
        rows = body['equipos']
        # Primero los vinculados, después en línea, después por nombre. Nunca los dados de baja.
        self.assertEqual([d['codigo'] for d in rows], [123456789, 234567891, 345678912])
        self.assertEqual([(d['vinculado'], d['cuenta']) for d in rows], [(True, 'ana'), (False, 'beto'), (False, '')])

    def test_version_invalid(self):
        for data in ({'version': 3}, {'version': '2'}, {'version': True}, {'version': 2, 'x': 1}, {'x': 1}, [],
                     {'version': 2, 'todos': 1}, {'todos': True}):
            response = self.post(self.devices, data)
            self.assertEqual((response.status_code, response.json()), (400, {'error': 'json_invalido'}), data)

    def test_link_and_unlink(self):
        self.assertEqual(self.post(self.link, {'codigo': 345678912, 'vincular': True}).json(),
                         {'error': 'sin_permiso'})
        self.grant('change_equipo')
        # Entrada 045: el de otra cuenta no se puede tomar sin ser administrador.
        response = self.post(self.link, {'codigo': 234567891, 'vincular': True})
        self.assertEqual((response.status_code, response.json()), (409, {'error': 'vinculado_a_otra_cuenta'}))
        with self.assertLogs('dispositivos.auditoria', 'WARNING') as logs:
            response = self.post(self.link, {'codigo': 345678912, 'vincular': True})
        self.assertEqual(response.json(), {'codigo': 345678912, 'vinculado': True})
        self.assertIn('Vinculación de equipo', logs.output[0])
        self.free.refresh_from_db()
        self.assertEqual(self.free.cuenta, self.user)
        self.assertEqual(self.post(self.link, {'codigo': 234567891, 'vincular': False}).status_code, 200)
        self.foreign.refresh_from_db()
        self.assertEqual(self.foreign.cuenta, self.other)  # desvincular solo afecta a los propios
        self.assertEqual(self.post(self.link, {'codigo': 345678912, 'vincular': False}).status_code, 200)
        self.free.refresh_from_db()
        self.assertIsNone(self.free.cuenta)

    def test_link_own_without_staff(self):
        self.grant('change_equipo')
        response = self.post(self.link, {'codigo': 123456789, 'vincular': False})
        self.assertEqual(response.json(), {'codigo': 123456789, 'vinculado': False})

    def test_admin_takes_device(self):
        self.grant('change_equipo')
        self.admin()
        self.assertEqual(self.post(self.link, {'codigo': 234567891, 'vincular': True}).json(),
                         {'codigo': 234567891, 'vinculado': True})
        self.foreign.refresh_from_db()
        self.assertEqual(self.foreign.cuenta, self.user)

    def test_link_invalid(self):
        self.grant('view_equipo', 'change_equipo')
        for data in ({'codigo': 345678912}, {'codigo': '345678912', 'vincular': True},
                     {'codigo': 345678912, 'vincular': 1}, {'codigo': 12, 'vincular': True},
                     {'codigo': 345678912, 'vincular': True, 'x': 0}):
            self.assertEqual(self.post(self.link, data).json(), {'error': 'json_invalido'}, data)
        self.assertEqual(self.post(self.link, {'codigo': 456789123, 'vincular': True}).json(),
                         {'error': 'equipo_desconocido'})  # dado de baja
        self.assertEqual(self.post(self.link, {'codigo': 999999999, 'vincular': True}).status_code, 404)

    def test_password_any_device_for_admin(self):
        self.grant('ver_contrasenas', 'view_equipo')
        self.assertEqual(self.post(self.password, {'codigo': 234567891, 'accion': 'ver'}).status_code, 404)
        self.admin()
        self.assertEqual(self.post(self.password, {'codigo': 234567891, 'accion': 'ver'}).json(),
                         {'clave': 'clave-prueba'})
