"""Acceso efectivo, edición de roles y textos de las nueve secciones del panel."""
from uuid import uuid4

from django.contrib.auth.models import Group, Permission, User
from django.test import TestCase
from django.urls import reverse
from django.utils.html import escape

from dispositivos.models import PanelText, PanelVisibility, ServerConfig
from proyecto.panel import SECTIONS


COMMON = {'equipos', 'clientes', 'sesiones', 'descargas'}
ALL = COMMON | {'gestor', 'versiones', 'configuracion', 'usuarios', 'roles'}


class PanelTests(TestCase):
    @classmethod
    def setUpTestData(cls):
        cls.admin_role = Group.objects.get(name='Administrador')
        cls.admin = User.objects.create_user('admin')
        cls.admin.groups.add(cls.admin_role)
        cls.tech = User.objects.create_user('tecnico')
        cls.tech.groups.add(Group.objects.get(name='Técnico'))
        cls.root = User.objects.create_superuser('root')
        cls.customize = reverse('customize_panel')

    def visibility(self, role, *sections):
        PanelVisibility.objects.update_or_create(group=role, defaults={'sections': list(sections)})

    def check_menu(self, user, expected):
        self.client.force_login(user)
        response = self.client.get(reverse('mi_cuenta'))
        self.assertContains(response, 'Mi cuenta')
        self.assertContains(response, 'Cerrar sesión')
        menu = response.content.decode().split('<nav class="nav">')[1].split('</nav>')[0]
        self.assertSetEqual({s.key for s in SECTIONS if f'href="{reverse(s.url)}"' in menu}, expected)
        self.assertEqual('class="buscador"' in response.content.decode(), 'equipos' in expected)

    def test_initial_roles_and_technician(self):
        self.check_menu(self.admin, ALL)
        self.check_menu(self.tech, COMMON)
        self.assertTrue(self.tech.has_perm('dispositivos.view_equipo'))
        self.assertEqual(self.client.get(reverse('versions')).status_code, 403)
        self.assertNotContains(self.client.get(reverse('equipos')), 'href="/versiones/"')
        self.assertNotContains(self.client.get(reverse('mi_cuenta')), 'Plataforma')

    def test_superuser_ignores_all_switches(self):
        self.visibility(self.admin_role)
        self.root.groups.add(self.admin_role)
        self.check_menu(self.root, ALL)
        for url in [s.url for s in SECTIONS] + ['customize_panel']:
            with self.subTest(url=url):
                self.assertEqual(self.client.get(reverse(url)).status_code, 200)

    def test_hidden_even_with_all_permissions(self):
        self.visibility(self.admin_role)
        self.check_menu(self.admin, set())
        self.assertRedirects(self.client.get('/'), reverse('mi_cuenta'))
        self.assertRedirects(self.client.get(reverse('ingresar')), reverse('mi_cuenta'))
        ServerConfig.objects.create(pk=1, downloads_enabled=True)
        pk = uuid4()
        for section in SECTIONS:
            with self.subTest(section=section.key):
                self.assertEqual(self.client.get(reverse(section.url)).status_code, 403)
        for url, args in [('ficha', [pk]), ('download', ['x64']), ('client_edit', [1]),
                          ('usuario_nuevo', []), ('usuario_editar', [self.tech.pk]),
                          ('rol_nuevo', []), ('rol_editar', [self.admin_role.pk]), ('customize_panel', [])]:
            with self.subTest(url=url):
                self.assertEqual(self.client.get(reverse(url, args=args)).status_code, 403)
        for url, args in [('cambiar_baja', [pk]), ('reveal', [pk]), ('equipment_action', []),
                          ('client_delete', [1]), ('client_action', []), ('gestor_ids', []),
                          ('versions', []), ('server_config', []), ('customize_panel', [])]:
            with self.subTest(url=url):
                self.assertEqual(self.client.post(reverse(url, args=args)).status_code, 403)
        self.client.logout()
        self.assertContains(self.client.get(reverse('downloads')), 'Descargar la aplicación')
        self.assertEqual(self.client.get(reverse('download', args=['desconocido'])).status_code, 404)

    def test_roles_combine_but_visibility_alone_grants_nothing(self):
        role = Group.objects.create(name='Inventario')
        self.visibility(role, 'versiones', 'usuarios')
        self.tech.groups.add(role)
        self.check_menu(self.tech, COMMON | {'versiones'})
        self.assertEqual(self.client.get(reverse('versions')).status_code, 200)
        self.assertEqual(self.client.get(reverse('usuarios')).status_code, 403)
        self.tech.groups.clear()
        self.tech.user_permissions.add(Permission.objects.get(codename='view_equipo'))
        self.check_menu(self.tech, set())
        self.assertEqual(self.client.get(reverse('equipos')).status_code, 403)

    def test_hidden_links_and_landing(self):
        self.visibility(self.admin_role, 'usuarios', 'clientes', 'versiones')
        self.check_menu(self.admin, {'usuarios', 'clientes', 'versiones'})
        self.assertRedirects(self.client.get('/'), reverse('clients'))
        self.assertNotContains(self.client.get(reverse('usuarios')), 'href="/roles/"')
        self.assertNotContains(self.client.get(reverse('versions')), 'href="/descargas/"')
        self.visibility(self.admin_role, 'equipos')
        self.assertNotContains(self.client.get(reverse('equipos')), 'href="/descargas/"')

    def test_role_form_defaults_save_and_disable_all(self):
        self.client.force_login(self.admin)
        url = reverse('rol_nuevo')
        page = self.client.get(url)
        self.assertContains(page, 'Mostrar en el panel', count=9)
        self.assertSetEqual(set(page.context['form']['sections'].value()), COMMON)
        self.assertRedirects(self.client.post(url, {'name': 'Soporte'}), reverse('roles'))
        role = Group.objects.get(name='Soporte')
        self.assertSetEqual(set(role.panel_visibility.sections), COMMON)
        edit = reverse('rol_editar', args=[role.pk])
        data = {'name': role.name, 'sections_present': '1', 'permisos': ['dispositivos.view_equipo']}
        self.assertRedirects(self.client.post(edit, dict(data, sections=['versiones'])), reverse('roles'))
        self.assertEqual(self.client.get(edit).context['form']['sections'].value(), ['versiones'])
        invalid = self.client.post(edit, dict(data, sections=['desconocida']))
        self.assertIn('sections', invalid.context['form'].errors)
        self.assertEqual(PanelVisibility.objects.get(group=role).sections, ['versiones'])
        self.assertRedirects(self.client.post(edit, data), reverse('roles'))
        self.assertEqual(PanelVisibility.objects.get(group=role).sections, [])

    def test_cannot_remove_own_access_with_hidden_users(self):
        role = Group.objects.create(name='Usuarios ocultos')
        role.permissions.set(self.admin_role.permissions.all())
        self.client.force_login(self.admin)
        response = self.client.post(reverse('usuario_editar', args=[self.admin.pk]),
                                    {'username': 'admin', 'is_active': 'on', 'roles': [role.pk]})
        self.assertContains(response, 'No podés quitarte el acceso a Usuarios')
        self.assertTrue(self.admin.groups.filter(pk=self.admin_role.pk).exists())

    def test_hiding_own_role_editor_returns_to_account(self):
        self.client.force_login(self.admin)
        edit = reverse('rol_editar', args=[self.admin_role.pk])
        data = {'name': self.admin_role.name, 'sections': ['equipos'],
                'permisos': ['auth.view_group', 'auth.change_group', 'dispositivos.view_equipo']}
        self.assertRedirects(self.client.post(edit, data), reverse('mi_cuenta'))
        self.assertEqual(self.client.get(edit).status_code, 403)

    def test_customization_requires_admin_even_with_group_permissions(self):
        role = Group.objects.create(name='Editor')
        role.permissions.set(self.admin_role.permissions.all())
        self.visibility(role, 'roles')
        self.tech.groups.add(role)
        self.client.force_login(self.tech)
        self.assertNotContains(self.client.get(reverse('roles')), 'Personalizar panel')
        self.assertEqual(self.client.get(self.customize).status_code, 403)
        self.assertEqual(self.client.post(self.customize, {'name_roles': 'Otro'}).status_code, 403)
        self.assertFalse(PanelText.objects.exists())

    def test_global_texts_and_escaping(self):
        self.client.force_login(self.admin)
        self.assertContains(self.client.get(reverse('roles')), 'Personalizar panel')
        self.assertContains(self.client.get(self.customize), 'data-restablecer', count=9)
        data = {}
        for section in SECTIONS:
            data['name_' + section.key] = f'<b>{section.key} & "grupo"</b>'
            data['description_' + section.key] = f'<script>alert("{section.key}")</script>'
        self.assertRedirects(self.client.post(self.customize, data), self.customize)
        for section in SECTIONS:
            with self.subTest(key=section.key):
                page = self.client.get(reverse(section.url))
                name = escape(data['name_' + section.key])
                self.assertContains(page, f'<title>{name} · Kairos Remote</title>')
                self.assertContains(page, f'<span>{name}</span>')
                self.assertContains(page, f'<h1>{name}</h1>')
                self.assertContains(page, escape(data['description_' + section.key]))
                self.assertNotContains(page, data['description_' + section.key])
        self.client.force_login(self.tech)
        self.assertContains(self.client.get(reverse('equipos')), escape(data['name_equipos']))
        self.client.logout()
        self.assertContains(self.client.get(reverse('downloads')), escape(data['description_descargas']))

    def test_limits_and_restore(self):
        self.client.force_login(self.root)
        data = {'name_versiones': 'a' * 40, 'description_versiones': 'b' * 240}
        self.assertRedirects(self.client.post(self.customize, data), self.customize)
        invalid = self.client.post(self.customize, {k: v + 'c' for k, v in data.items()})
        self.assertSetEqual(set(invalid.context['form'].errors), set(data))
        self.assertEqual(PanelText.objects.get(pk='versiones').name, 'a' * 40)
        self.client.post(self.customize, {'name_versiones': '   '})
        page = self.client.get(reverse('versions'))
        self.assertContains(page, '<h1>Versiones de la app</h1>')
        self.assertContains(page, 'b' * 240)
        self.client.post(self.customize, {'description_versiones': ''})
        self.assertFalse(PanelText.objects.exists())
        self.assertContains(self.client.get(reverse('versions')), 'Qué versión usa cada equipo')
