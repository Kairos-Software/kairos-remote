"""Eliminación desde el panel y edición acotada del perfil propio."""
from django.contrib.auth.models import Group, Permission, User
from django.test import Client, TestCase
from django.urls import reverse

from dispositivos.models import Equipo, PanelVisibility


class AccountTests(TestCase):
    @classmethod
    def setUpTestData(cls):
        cls.root = User.objects.create_superuser('principal')
        cls.admin = User.objects.create_user('admin')
        cls.role = Group.objects.get(name='Administrador')
        cls.admin.groups.add(cls.role)
        cls.target = User.objects.create_user('operador')
        cls.team = Group.objects.create(name='Equipo de prueba')
        cls.target.groups.add(cls.team)
        PanelVisibility.objects.create(group=cls.team, sections=['equipos'])
        cls.user_url = reverse('usuario_eliminar', args=[cls.target.pk])
        cls.role_url = reverse('rol_eliminar', args=[cls.team.pk])

    def setUp(self):
        self.client.force_login(self.admin)

    def test_post_csrf_confirmation_and_invalid_ids(self):
        secure = Client(enforce_csrf_checks=True)
        secure.force_login(self.admin)
        for url in (self.user_url, self.role_url):
            self.assertEqual(self.client.get(url).status_code, 405)
            self.assertEqual(secure.post(url, {'confirmo': 'si'}).status_code, 403)
            for data in ({}, {'confirmo': 'no'}):
                self.assertEqual(self.client.post(url, data).status_code, 302)
        self.assertTrue(User.objects.filter(pk=self.target.pk).exists())
        self.assertTrue(Group.objects.filter(pk=self.team.pk).exists())
        for prefix in ('usuarios', 'roles'):
            for pk in ('0', 'abc', '9' * 35):
                self.assertEqual(self.client.post(f'/{prefix}/{pk}/eliminar/', {'confirmo': 'si'}).status_code, 404)
                self.assertEqual(self.client.get(f'/{prefix}/{pk}/').status_code, 404)

    def test_permissions_independent_of_edit(self):
        self.role.permissions.remove(*Permission.objects.filter(codename__in=['delete_user', 'delete_group']))
        for url, listing in [(self.user_url, 'usuarios'), (self.role_url, 'roles')]:
            self.assertNotContains(self.client.get(reverse(listing)), url)
            self.assertEqual(self.client.post(url, {'confirmo': 'si'}).status_code, 403)
        self.role.permissions.add(*Permission.objects.filter(codename__in=['delete_user', 'delete_group']))
        PanelVisibility.objects.update_or_create(group=self.role, defaults={'sections': []})
        for url in (self.user_url, self.role_url):
            self.assertEqual(self.client.post(url, {'confirmo': 'si'}).status_code, 403)

    def test_count_distinct_devices_and_clear_only_deleted_user(self):
        for i, (account, session) in enumerate([(self.target, self.target), (self.admin, self.target),
                                                (self.target, self.admin)], 1):
            Equipo.objects.create(codigo=123456780+i, token_hash=bytes([i])*32,
                                  cuenta=account, sesion_cuenta=session)
        for url in (reverse('usuarios'), reverse('usuario_editar', args=[self.target.pk])):
            page = self.client.get(url)
            self.assertContains(page, self.user_url)
            self.assertContains(page, 'Equipos afectados: 3')
            self.assertNotContains(page, reverse('usuario_eliminar', args=[self.admin.pk]))
        self.assertRedirects(self.client.post(self.user_url, {'confirmo': 'si'}), reverse('usuarios'))
        self.assertFalse(User.objects.filter(pk=self.target.pk).exists())
        self.assertEqual(list(Equipo.objects.order_by('codigo').values_list('cuenta_id', 'sesion_cuenta_id')),
                         [(None, None), (self.admin.pk, None), (None, self.admin.pk)])

    def test_self_hidden_and_last_superuser(self):
        url = reverse('usuario_eliminar', args=[self.root.pk])
        own = reverse('usuario_eliminar', args=[self.admin.pk])
        self.assertEqual(self.client.post(url, {'confirmo': 'si'}).status_code, 404)
        self.assertContains(self.client.post(own, {'confirmo': 'si'}, follow=True), 'tu propia cuenta')
        self.client.force_login(self.root)
        other = User.objects.create_superuser('segundo', is_active=False)
        self.assertContains(self.client.post(url, {'confirmo': 'si'}, follow=True), 'último superusuario activo')
        other.is_active = True
        other.save()
        self.assertContains(self.client.post(url, {'confirmo': 'si'}, follow=True), 'tu propia cuenta')
        self.client.force_login(other)
        self.assertRedirects(self.client.post(url, {'confirmo': 'si'}), reverse('usuarios'))
        self.assertEqual(list(User.objects.filter(is_superuser=True)), [other])

    def test_role_members_and_cascade(self):
        for url in (reverse('roles'), reverse('rol_editar', args=[self.team.pk])):
            page = self.client.get(url)
            self.assertContains(page, self.role_url)
            self.assertContains(page, 'Usuarios con este rol: 1')
        self.assertRedirects(self.client.post(self.role_url, {'confirmo': 'si'}), reverse('roles'))
        self.assertFalse(Group.objects.filter(pk=self.team.pk).exists())
        self.assertFalse(PanelVisibility.objects.filter(group_id=self.team.pk).exists())
        self.target.refresh_from_db()
        self.assertFalse(self.target.groups.exists())

    def test_own_role_requires_remaining_visibility_and_permissions(self):
        url = reverse('rol_eliminar', args=[self.role.pk])
        self.admin.groups.add(self.team)
        self.team.permissions.set(self.role.permissions.all())
        for section in ['usuarios', 'roles']:
            PanelVisibility.objects.filter(group=self.team).update(sections=[section])
            self.assertContains(self.client.post(url, {'confirmo': 'si'}, follow=True), 'sin acceso')
        PanelVisibility.objects.filter(group=self.team).update(sections=['usuarios', 'roles'])
        for codename in ['view_user', 'change_user', 'view_group', 'change_group']:
            permission = Permission.objects.get(codename=codename)
            self.team.permissions.remove(permission)
            self.assertContains(self.client.post(url, {'confirmo': 'si'}, follow=True), 'sin acceso')
            self.team.permissions.add(permission)
        self.assertRedirects(self.client.post(url, {'confirmo': 'si'}), reverse('roles'))
        self.assertFalse(Group.objects.filter(pk=self.role.pk).exists())

    def test_profile_only_updates_personal_fields(self):
        self.client.force_login(self.target)
        url = reverse('editar_datos')
        self.assertContains(self.client.get(reverse('mi_cuenta')), url)
        self.assertEqual(self.client.get(url).status_code, 405)
        data = dict(first_name='Luz', last_name='Díaz', email='mal', is_superuser='on',
                    username='cambio', roles=[self.role.pk])
        self.assertIn('email', self.client.post(url, data).context['datos'].errors)
        self.target.refresh_from_db()
        self.assertEqual(self.target.first_name, '')
        data['email'] = 'luz@example.org'
        self.assertRedirects(self.client.post(url, data), reverse('mi_cuenta'))
        self.target.refresh_from_db()
        self.assertEqual((self.target.get_full_name(), self.target.email), ('Luz Díaz', 'luz@example.org'))
        self.assertEqual(self.target.username, 'operador')
        self.assertFalse(self.target.is_superuser)
        self.assertEqual(list(self.target.groups.all()), [self.team])
        self.client.logout()
        self.assertEqual(self.client.post(url, data).status_code, 302)
