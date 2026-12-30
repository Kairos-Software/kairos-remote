"""Lotes, ficha y clientes. Todos los datos y secretos son de prueba."""
import uuid
from unittest.mock import patch

from cryptography.fernet import Fernet
from django.contrib.auth.models import Group, User
from django.contrib.messages import get_messages
from django.db import DatabaseError, connection, transaction
from django.test import Client, TestCase, override_settings
from django.urls import reverse
from django.utils import timezone

from dispositivos.models import Cliente, Equipo
from dispositivos.secretos import check_secret_key, cipher
from relay.models import Sesion


class ManagementTests(TestCase):
    @classmethod
    def setUpTestData(cls):
        for role in ('Administrador', 'Supervisor', 'Técnico'):
            user = User.objects.create_user(role)
            user.groups.add(Group.objects.get(name=role))
        cls.admin = User.objects.get(username='Administrador')
        cls.person = Cliente.objects.create(apellido='López', nombre='Eva')
        cls.other = Cliente.objects.create(apellido='Díaz')
        cls.pc = Equipo.objects.create(token_hash=b'a'*32, codigo=123000100, cuenta=cls.admin,
                                       fabricante='Prueba', modelo='Inventario', cliente=cls.person)
        cls.mobile = Equipo.objects.create(token_hash=b'b'*32, codigo=123000200)
        cls.ids = [str(cls.pc.pk), str(cls.mobile.pk)]
        cls.sheet = reverse('ficha', args=[cls.pc.pk])
        cls.secret = reverse('reveal', args=[cls.pc.pk])

    def setUp(self):
        self.client.force_login(self.admin)

    def batch(self, action, query='', **kwargs):
        data = {'accion': action, 'ids': self.ids, **kwargs}
        return self.client.post(reverse('equipment_action') + query, data)

    def test_multiple(self):
        self.assertEqual(self.batch('asignar', cliente=self.other.pk).status_code, 302)
        self.assertEqual(self.other.equipos.count(), 2)
        self.batch('asignar', cliente='')
        self.assertEqual(Equipo.objects.filter(cliente=None).count(), 2)
        self.batch('desactivar')
        self.assertFalse(Equipo.objects.activos().exists())
        self.assertContains(self.client.get('/equipos/?estado=baja'), 'Reactivar')
        self.batch('reactivar', '?estado=baja')
        self.assertEqual(Equipo.objects.activos().count(), 2)
        self.batch('eliminar')
        self.assertEqual(Equipo.objects.count(), 2)
        self.batch('eliminar', confirmo='si')
        self.assertEqual(Equipo.objects.count(), 0)
        new = Equipo.objects.create(token_hash=b'c'*32, codigo=self.pc.codigo)
        with self.assertRaises(DatabaseError), transaction.atomic():
            new.delete()

    def test_delete_sessions_and_release_ids(self):
        other = Equipo.objects.create(token_hash=b'c'*32, codigo=123000300)
        for source, target in [(self.pc, other), (other, self.mobile), (self.pc, self.mobile), (other, None)]:
            Sesion.objects.create(id=uuid.uuid4(), tecnico=source, receptor=target,
                                  codigo_destino=target.codigo if target else 888888888,
                                  permisos_pedidos=1, estado='finalizada', solicitada=timezone.now())
        self.assertContains(self.client.get('/equipos/'), 'También se borra su historial de sesiones y el ID queda libre.')
        self.batch('eliminar')
        self.assertEqual(Sesion.objects.count(), 4)
        self.assertEqual(Equipo.objects.count(), 3)
        result = self.batch('eliminar', confirmo='si')
        self.assertIn('Equipos eliminados · 2. Sesiones eliminadas · 3.',
                      [str(m) for m in get_messages(result.wsgi_request)])
        self.assertEqual(Equipo.objects.get(), other)
        self.assertEqual(Sesion.objects.get().codigo_destino, 888888888)
        with connection.cursor() as cursor:
            cursor.execute('SELECT count(*) FROM dispositivos_codigos_retirados WHERE codigo IN (%s, %s)',
                           [self.pc.codigo, self.mobile.codigo])
            self.assertEqual(cursor.fetchone()[0], 0)
        Equipo.objects.create(token_hash=b'd'*32, codigo=self.mobile.codigo)

    def test_delete_rolls_back_history_on_error(self):
        Sesion.objects.create(id=uuid.uuid4(), tecnico=self.pc, receptor=self.mobile,
                              codigo_destino=self.mobile.codigo, permisos_pedidos=1,
                              estado='finalizada', solicitada=timezone.now())
        with patch('dispositivos.models.EquipoQuerySet.delete', side_effect=DatabaseError), self.assertRaises(DatabaseError):
            self.batch('eliminar', confirmo='si')
        self.assertEqual(Equipo.objects.count(), 2)
        self.assertEqual(Sesion.objects.count(), 1)

    def test_invalid_selection(self):
        page = self.client.get('/equipos/?mis_equipos=on')
        self.assertEqual(list(page.context['pagina']), [self.pc])
        self.assertContains(page, 'Cuenta')
        for ids in ([], ['x'], self.ids + ['bad'], [self.ids[0]]*2, [str(uuid.uuid4())]):
            self.batch('eliminar', ids=ids, confirmo='si')
        self.batch('eliminar', '?mis_equipos=on', confirmo='si')
        self.assertEqual(Equipo.objects.count(), 2)
        for value in (9999999, 'bad', '9'*30):
            self.batch('asignar', cliente=value)
        self.assertEqual(self.person.equipos.count(), 1)

    def test_csrf_and_permissions(self):
        secure = Client(enforce_csrf_checks=True)
        secure.force_login(self.admin)
        for url in (reverse('client_action'), reverse('equipment_action'), self.secret):
            self.assertEqual(secure.post(url).status_code, 403)
            self.assertEqual(self.client.get(url).status_code, 405)
        self.client.force_login(User.objects.get(username='Técnico'))
        for action in ('asignar', 'eliminar', 'reactivar', 'desactivar'):
            self.assertEqual(self.batch(action).status_code, 403)
        self.assertEqual(self.client.post(reverse('client_action')).status_code, 403)
        # Entrada 051: un equipo de otra cuenta no existe para él; en uno propio, sin permiso de edición, 403.
        self.assertEqual(self.client.post(self.sheet, {'clave_usuario': 'prueba'}).status_code, 404)
        Equipo.objects.filter(pk=self.mobile.pk).update(cuenta=User.objects.get(username='Técnico'))
        propio = reverse('ficha', args=[self.mobile.pk])
        self.assertEqual(self.client.post(propio, {'clave_usuario': 'prueba'}).status_code, 403)

    def test_actions_match_role_and_accept_real_csrf(self):
        secure = Client(enforce_csrf_checks=True)
        supervisor = User.objects.get(username='Supervisor')
        Equipo.objects.update(cuenta=supervisor)  # entrada 051: ve los equipos de su cuenta y sus clientes
        Cliente.objects.update(propietario=supervisor)
        secure.force_login(supervisor)
        page = secure.get('/equipos/')
        self.assertContains(page, 'Asignar cliente')
        self.assertNotContains(page, 'data-eliminar')
        self.assertNotContains(page, 'value="desactivar"')
        result = secure.post(reverse('equipment_action'), dict(accion='asignar', cliente=self.other.pk,
                             ids=self.ids, csrfmiddlewaretoken=secure.cookies['csrftoken'].value))
        self.assertEqual(result.status_code, 302)
        self.assertEqual(self.other.equipos.count(), 2)
        self.assertEqual(secure.post(reverse('equipment_action'), dict(accion='eliminar', ids=self.ids,
                         confirmo='si', csrfmiddlewaretoken=secure.cookies['csrftoken'].value)).status_code, 403)
        self.assertContains(self.client.get('/equipos/'), '<dialog')
        self.assertContains(self.client.get('/clientes/'), 'Seleccionar todos los visibles')

    def test_clients(self):
        self.assertEqual(self.client.post('/clientes/', dict(nombre='Eva', apellido='López', celular='+54 9 (11) 23',
                         correo='eva@example.org', familia='Familiares', numero=123)).status_code, 302)
        person = Cliente.objects.get(correo='eva@example.org')
        self.assertEqual(person.pais, 'Argentina')
        self.assertRegex(str(person.numero), r'^[1-9][0-9]{5}$')
        self.assertNotEqual(person.numero, self.person.numero)
        for query in ['López', 'Eva', 'Familiares', '(11)', 'eva@', str(person.numero)]:
            self.assertContains(self.client.get('/clientes/', {'q': query}), 'https://wa.me/5491123')
        self.assertNotContains(self.client.get('/clientes/?q=Ausente'), 'https://wa.me/')
        self.assertContains(self.client.get('/clientes/'), '1 equipo')
        self.client.post(reverse('client_edit', args=[person.pk]), dict(nombre='Ana', numero=123456))
        self.assertEqual(Cliente.objects.get(pk=person.pk).numero, person.numero)
        self.assertEqual(self.client.post('/clientes/', {'apellido': 'A', 'correo': 'mal'}).status_code, 200)
        self.assertEqual(Cliente.objects.count(), 3)

    def test_pagination(self):
        for i in range(52):
            Cliente.objects.create(apellido=f'Cliente {i:02d}')
        page = self.client.get('/clientes/')
        self.assertEqual(len(page.context['clients']), 50)
        self.client.post(reverse('client_action'), dict(accion='eliminar', confirmo='si',
                         ids=[page.context['clients'][0].pk, self.person.pk]))
        self.assertEqual(Cliente.objects.count(), 54)

    def test_number_collision(self):
        with patch('dispositivos.models.secrets.randbelow', side_effect=[self.person.numero - 100000, 0, 1, 2]):
            person = Cliente.objects.create(nombre='Otro')
        self.assertNotEqual(person.numero, self.person.numero)

    def test_delete_clients(self):
        ids = [self.person.pk, self.other.pk]
        url = reverse('client_action')
        data = dict(accion='eliminar', ids=ids, confirmo='si')
        for invalid in ([], ['x'], [self.person.pk, 99999], ids + ids):
            self.client.post(url, dict(data, ids=invalid))
        self.client.post(url + '?q=Eva', data)
        self.client.post(url, dict(data, confirmo='no'))
        self.assertEqual(Cliente.objects.count(), 2)
        self.client.post(url, data)
        self.assertFalse(Cliente.objects.exists())
        self.assertEqual(Equipo.objects.filter(cliente=None).count(), 2)

    def test_encryption_and_reveal(self):
        supervisor = User.objects.get(username='Supervisor')
        Equipo.objects.filter(pk=self.pc.pk).update(cuenta=supervisor)  # entrada 051
        self.client.force_login(supervisor)
        page = self.client.get(self.sheet)
        self.assertContains(page, 'value="Prueba"')
        self.assertContains(page, 'value="Inventario"')
        data = dict(marca='Manual', modelo_manual='Equipo 1', tipo='notebook', serie='S1', parte='P1',
                    clave_usuario='  prueba-local  ', clave_remoto='prueba-remota')
        invalid = self.client.post(self.sheet, dict(data, tipo='inexistente'))
        self.assertEqual(invalid.status_code, 200)
        self.assertNotContains(invalid, 'prueba-remota')
        self.assertEqual(self.client.post(self.sheet, data).status_code, 302)
        self.pc.refresh_from_db()
        self.assertEqual((self.pc.modelo, self.pc.modelo_manual, self.pc.marca), ('Inventario', 'Equipo 1', 'Manual'))
        self.assertEqual((self.pc.tipo, self.pc.serie, self.pc.parte), ('notebook', 'S1', 'P1'))
        for field in ('usuario', 'remoto'):
            raw = bytes(Equipo.objects.values_list(field + '_cifrado', flat=True).get(pk=self.pc.pk))
            self.assertNotIn(data['clave_' + field].encode(), raw)
            self.assertEqual(cipher().decrypt(raw).decode(), data['clave_' + field])
            self.assertEqual(self.client.post(self.secret, {'tipo': field}).status_code, 403)
        self.client.post(self.sheet, dict(data, clave_usuario='', clave_remoto=''))
        self.client.force_login(self.admin)
        page = self.client.get(self.sheet)
        self.assertContains(page, '••••••••', count=2)
        self.assertNotContains(page, 'prueba-local')
        self.assertNotContains(page, 'prueba-remota')
        self.assertEqual(self.client.post(self.secret, {'tipo': 'otra'}).status_code, 400)
        with self.assertLogs('dispositivos.auditoria', 'WARNING') as captured:
            for field in ('usuario', 'remoto'):
                result = self.client.post(self.secret, {'tipo': field})
                self.assertIn('no-store', result['Cache-Control'])
                self.assertEqual(result.json(), {'clave': data['clave_' + field]})
                self.assertNotIn(data['clave_' + field], str(captured.output))
        self.assertIn('Administrador', str(captured.output))
        with override_settings(KAIROS_CLAVE_SECRETOS=Fernet.generate_key().decode()):
            self.assertEqual(self.client.post(self.secret, {'tipo': 'usuario'}).status_code, 503)

    @override_settings(KAIROS_CLAVE_SECRETOS='')
    def test_keys(self):
        self.assertEqual(check_secret_key(None)[0].id, 'dispositivos.W001')
        with override_settings(KAIROS_CLAVE_SECRETOS='mal'):
            self.assertEqual(check_secret_key(None)[0].id, 'dispositivos.E001')
        key = Fernet.generate_key()
        with override_settings(KAIROS_CLAVE_SECRETOS=key.decode()):
            self.assertEqual(check_secret_key(None), [])
            self.assertEqual(cipher().decrypt(Fernet(key).encrypt(b'prueba')), b'prueba')
