"""Operaciones individuales y por lote de la entrada 049."""
import uuid
from unittest.mock import patch

from django.contrib.auth.models import Group, Permission, User
from django.db import connection
from django.db.migrations.executor import MigrationExecutor
from django.test import Client, TestCase
from django.urls import reverse
from django.utils import timezone

from dispositivos.apps import crear_roles
from dispositivos.management_views import ConfigForm
from dispositivos.models import Cliente, Equipo, ReleaseDraft, ServerConfig
from relay.models import Sesion
from relay.vistas import ConfigRelayForm


class PanelActionTests(TestCase):
    @classmethod
    def setUpTestData(cls):
        cls.admin = User.objects.create_user('admin')
        cls.role = Group.objects.get(name='Administrador')
        cls.admin.groups.add(cls.role)
        cls.tech = User.objects.create_user('tecnico')
        cls.tech.groups.add(Group.objects.get(name='Técnico'))
        cls.inactive = User.objects.create_user('inactivo', is_active=False)
        cls.root = User.objects.create_superuser('reservado')
        cls.person = Cliente.objects.create(nombre='Cliente')
        cls.pc = Equipo.objects.create(codigo=123123123, token_hash=b'a'*32, cliente=cls.person,
                                       cuenta=cls.admin, sesion_cuenta=cls.admin)
        cls.other = Equipo.objects.create(codigo=123123124, token_hash=b'b'*32)
        cls.ids = [str(cls.pc.pk), str(cls.other.pk)]
        cls.sheet = reverse('ficha', args=[cls.pc.pk])
        cls.draft = ReleaseDraft.objects.create(version='1.2.3', arch='x86', digest='a'*64,
                                                payload=b'prueba', author='admin')

    def setUp(self):
        self.client.force_login(self.admin)

    def test_delete_guards(self):
        secure = Client(enforce_csrf_checks=True)
        secure.force_login(self.admin)
        for route, obj, permission in [('equipment_delete', self.pc, 'delete_equipo'),
                                       ('client_delete', self.person, 'delete_cliente'),
                                       ('draft_delete', self.draft, 'add_releasedraft')]:
            url = reverse(route, args=[obj.pk])
            self.assertEqual(self.client.get(url).status_code, 405)
            self.assertEqual(secure.post(url, {'confirmo': 'si'}).status_code, 403)
            missing = uuid.uuid4() if obj == self.pc else 0
            self.assertEqual(self.client.post(reverse(route, args=[missing]), {'confirmo': 'si'}).status_code, 404)
            for data in ({}, {'confirmo': 'no'}):
                self.assertEqual(self.client.post(url, data).status_code, 302)
            self.role.permissions.remove(Permission.objects.get(codename=permission))
            self.assertEqual(self.client.post(url, {'confirmo': 'si'}).status_code, 403)
            obj.refresh_from_db()
        self.assertNotContains(self.client.get(self.sheet), 'Eliminar equipo definitivamente')
        self.assertNotContains(self.client.get(reverse('versions')), 'Eliminar borrador')
        self.assertNotContains(self.client.get(reverse('client_edit', args=[self.person.pk])), 'Eliminar cliente')

    def test_delete_single_device_and_sessions(self):
        self.assertContains(self.client.get(self.sheet), 'Eliminar equipo definitivamente')
        for source, target in [(self.pc, self.other), (self.other, self.pc)]:
            Sesion.objects.create(id=uuid.uuid4(), tecnico=source, receptor=target,
                                  codigo_destino=target.codigo, permisos_pedidos=1,
                                  estado='finalizada', solicitada=timezone.now())
        url = reverse('equipment_delete', args=[self.pc.pk])
        self.assertRedirects(self.client.post(url, {'confirmo': 'si'}), reverse('equipos'))
        self.assertEqual(Equipo.objects.get(), self.other)
        self.assertFalse(Sesion.objects.exists())
        Equipo.objects.create(codigo=self.pc.codigo, token_hash=b'c'*32)

    def test_sheet_account_independent_of_session(self):
        page = self.client.get(self.sheet)
        for label in ['Cuenta a la que está agregado', 'Sin agregar a ninguna cuenta', 'Sesión en la app · admin']:
            self.assertContains(page, label)
        for text in ['name="sesion_cuenta"', 'inactivo', 'reservado']:
            self.assertNotContains(page, text)
        for value in ['x', 0, '9'*32, 999999, self.inactive.pk, self.root.pk]:
            page = self.client.post(self.sheet, {'cuenta': value})
            self.assertIn('cuenta', page.context['formulario'].errors)
        self.pc.refresh_from_db()
        self.assertEqual(self.pc.cuenta, self.admin)
        for data, expected in [({'cuenta': self.tech.pk}, self.tech), ({'alias': 'Caja'}, self.tech),
                               ({'cuenta': ''}, None)]:
            self.assertRedirects(self.client.post(self.sheet, dict(data, sesion_cuenta=self.tech.pk)), self.sheet)
            self.pc.refresh_from_db()
            self.assertEqual(self.pc.cuenta, expected)
            self.assertEqual(self.pc.sesion_cuenta, self.admin)

    def test_preserve_unavailable_account(self):
        for account in [self.inactive, self.root]:
            Equipo.objects.filter(pk=self.pc.pk).update(cuenta=account)
            page = self.client.get(self.sheet)
            self.assertContains(page, 'Conservar la cuenta actual')
            current = page.context['formulario']['cuenta'].value()
            self.assertRedirects(self.client.post(self.sheet, {'cuenta': current, 'alias': 'Caja'}), self.sheet)
            self.pc.refresh_from_db()
            self.assertEqual(self.pc.cuenta, account)

    def test_batch_accounts(self):
        page = self.client.get(reverse('equipos'))
        self.assertContains(page, 'Agregar a una cuenta')
        self.assertContains(page, 'Quitar de la cuenta')
        url = reverse('equipment_action')
        add = dict(accion='agregar_cuenta', ids=self.ids)
        remove = dict(accion='quitar_cuenta', ids=self.ids)
        for value in ['', 'abc', '-1', '01', '9'*32, 999999, self.inactive.pk, self.root.pk]:
            self.client.post(url, dict(add, cuenta=value))
        self.client.post(url, dict(add, cuenta=self.tech.pk, ids=self.ids + ['mal']))
        self.pc.refresh_from_db()
        self.other.refresh_from_db()
        self.assertEqual(self.pc.cuenta, self.admin)
        self.assertIsNone(self.other.cuenta)
        self.client.post(url, dict(add, cuenta=self.tech.pk))
        self.assertEqual(Equipo.objects.filter(cuenta=self.tech).count(), 2)
        self.client.post(url, remove)
        self.assertEqual(Equipo.objects.filter(cuenta=None).count(), 2)
        self.pc.refresh_from_db()
        self.assertEqual((self.pc.sesion_cuenta, self.pc.cliente), (self.admin, self.person))
        self.client.force_login(self.tech)
        for data in (dict(add, cuenta=self.tech.pk), remove):
            self.assertEqual(self.client.post(url, data).status_code, 403)
        self.assertEqual(self.client.post(self.sheet, {'cuenta': self.tech.pk}).status_code, 404)  # no es suyo (051)
        Equipo.objects.filter(pk=self.pc.pk).update(cuenta=self.tech)
        self.assertNotContains(self.client.get(self.sheet), 'name="cuenta"')  # sin permiso de edición

    def test_clients_delete_unlinks_and_zero_does_not_create(self):
        self.assertEqual(self.client.post('/clientes/0/', {'nombre': 'Otro'}).status_code, 404)
        page = self.client.get(reverse('client_edit', args=[self.person.pk]))
        self.assertContains(page, 'Eliminar cliente')
        url = reverse('client_delete', args=[self.person.pk])
        self.assertRedirects(self.client.post(url, {'confirmo': 'si'}), reverse('clients'))
        self.assertFalse(Cliente.objects.exists())
        self.pc.refresh_from_db()
        self.assertIsNone(self.pc.cliente)
        self.assertEqual(self.pc.cuenta, self.admin)

    def test_draft_delete_old_and_new(self):
        for i in range(20):
            ReleaseDraft.objects.create(version=f'2.0.{i}', arch='apk', digest=str(i), payload=b'x', author='admin')
        url = reverse('draft_delete', args=[self.draft.pk])
        self.assertContains(self.client.get(reverse('versions'), {'pagina': 2}), url)
        self.assertRedirects(self.client.post(url, {'confirmo': 'si'}), reverse('versions'))
        self.assertFalse(ReleaseDraft.objects.filter(pk=self.draft.pk).exists())
        self.client.force_login(self.root)
        url = reverse('draft_delete', args=[ReleaseDraft.objects.first().pk])
        self.assertRedirects(self.client.post(url, {'confirmo': 'si'}), reverse('versions'))
        self.assertEqual(ReleaseDraft.objects.count(), 19)

    def test_server_and_relay_settings_are_independent(self):
        config = reverse('server_config')
        relay = reverse('gestor_ids')
        self.assertRedirects(self.client.post(config, dict(interval_seconds=20, support='Mesa',
                                                          downloads_enabled='on')), config)
        self.assertRedirects(self.client.post(relay, dict(relay_espera_respuesta=45,
                                                         relay_solicitudes_minuto=3)), relay)
        self.client.post(config, dict(interval_seconds=15, support='Soporte'))
        obj = ServerConfig.objects.get()
        self.assertEqual((obj.interval_seconds, obj.support, obj.downloads_enabled), (15, 'Soporte', False))
        self.assertEqual((obj.relay_espera_respuesta, obj.relay_solicitudes_minuto, obj.relay_acepta_sesiones),
                         (45, 3, False))

    def test_settings_preserve_concurrent_heartbeat(self):
        ServerConfig.objects.create(pk=1)
        for route, form, data in [('server_config', ConfigForm, dict(interval_seconds=20)),
                                  ('gestor_ids', ConfigRelayForm, dict(relay_espera_respuesta=30,
                                                                       relay_solicitudes_minuto=3))]:
            heartbeat = timezone.now()
            validate = form.is_valid

            def validate_during_heartbeat(instance):
                ServerConfig.objects.filter(pk=1).update(relay_senal=heartbeat)
                return validate(instance)

            with patch.object(form, 'is_valid', validate_during_heartbeat):
                self.assertEqual(self.client.post(reverse(route), data).status_code, 302)
            self.assertEqual(ServerConfig.objects.get().relay_senal, heartbeat)


class PermissionMigrationTests(TestCase):
    def test_upgrade_preserves_customizations(self):
        with connection.cursor() as cursor:
            cursor.execute('CREATE SCHEMA ensayo_permisos')
            cursor.execute('SET LOCAL search_path TO ensayo_permisos')
            old = [('dispositivos', '0011_sesion_cuenta')]
            new = [('dispositivos', '0012_permisos_eliminar')]
            MigrationExecutor(connection).migrate(old)
            admin = Group.objects.create(name='Administrador')
            other = Group.objects.create(name='Otro')
            change = Permission.objects.get(codename='change_user')
            admin.permissions.add(Permission.objects.get(codename='view_cliente'))
            other.permissions.add(change)
            MigrationExecutor(connection).migrate(new)
            self.assertEqual(list(admin.permissions.values_list('codename', flat=True)), ['view_cliente'])
            MigrationExecutor(connection).migrate(old)
            admin.permissions.add(change)
            MigrationExecutor(connection).migrate(new)
            self.assertSetEqual(set(admin.permissions.values_list('codename', flat=True)),
                                {'view_cliente', 'change_user', 'delete_user', 'delete_group'})
            self.assertEqual(list(other.permissions.all()), [change])

    def test_migrate_does_not_recreate_deleted_roles(self):
        Group.objects.get(name='Supervisor').delete()
        crear_roles(None, plan=[])
        self.assertFalse(Group.objects.filter(name='Supervisor').exists())
