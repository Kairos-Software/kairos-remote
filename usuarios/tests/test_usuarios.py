"""Usuarios, roles, cuenta propia y clientes desde las pantallas del panel (sin /admin/)."""
from django.contrib.auth.models import Group, Permission, User
from django.test import TestCase
from django.urls import reverse

from dispositivos.models import Cliente, Equipo

CLAVE = 'Kairos-prueba-2026'


def usuario(nombre, *roles, **extra):
    u = User.objects.create_user(nombre, password=CLAVE, **extra)
    for rol in roles:
        u.groups.add(Group.objects.get(name=rol))
    return u


class CuentasTests(TestCase):
    @classmethod
    def setUpTestData(cls):
        cls.jefe = User.objects.create_superuser('jefe', password=CLAVE)
        cls.admin = usuario('administrador', 'Administrador')
        cls.tecnico = usuario('tecnico', 'Técnico')

    def alta(self, **datos):
        base = {'username': 'nuevo', 'first_name': 'Ana', 'last_name': 'Paz', 'email': 'ana@prueba.invalid',
                'is_active': 'on', 'clave1': CLAVE, 'clave2': CLAVE,
                'roles': [Group.objects.get(name='Técnico').pk]}
        base.update(datos)
        return self.client.post(reverse('usuario_nuevo'), base)

    def test_admin_de_django_no_existe(self):
        self.client.force_login(self.jefe)
        for url in ('/admin/', '/admin/auth/user/', '/admin/login/'):
            self.assertEqual(self.client.get(url).status_code, 404)

    def test_rol_administrador_gestiona_cuentas(self):
        for permiso in ('auth.view_user', 'auth.add_user', 'auth.change_user', 'auth.view_group',
                        'auth.add_group', 'auth.change_group', 'dispositivos.change_serverconfig'):
            self.assertTrue(self.admin.has_perm(permiso), permiso)
        self.assertFalse(self.tecnico.has_perm('auth.view_user'))

    def test_sin_permiso_403(self):
        self.client.force_login(self.tecnico)
        for nombre in ('usuarios', 'usuario_nuevo', 'roles', 'rol_nuevo'):
            self.assertEqual(self.client.get(reverse(nombre)).status_code, 403, nombre)
        self.assertEqual(self.client.get(reverse('usuario_editar', args=[self.admin.pk])).status_code, 403)
        self.assertEqual(self.alta().status_code, 403)
        self.assertFalse(User.objects.filter(username='nuevo').exists())

    def test_crear_usuario_con_rol(self):
        self.client.force_login(self.admin)
        self.assertRedirects(self.alta(), reverse('usuarios'))
        u = User.objects.get(username='nuevo')
        self.assertEqual(list(u.groups.values_list('name', flat=True)), ['Técnico'])
        self.assertFalse(u.is_staff)
        self.assertTrue(u.has_perm('dispositivos.view_equipo'))
        self.assertTrue(self.client.login(username='nuevo', password=CLAVE))
        self.client.force_login(self.admin)
        self.assertContains(self.client.get(reverse('usuarios')), 'Ana Paz')

    def test_contrasenas_invalidas(self):
        self.client.force_login(self.admin)
        self.assertContains(self.alta(clave2='otra-distinta-123'), 'no coinciden')
        self.assertContains(self.alta(clave1='12345678901', clave2='12345678901'), 'dígitos')
        self.assertContains(self.alta(clave1='', clave2=''), 'obligatorio')
        self.assertFalse(User.objects.filter(username='nuevo').exists())

    def test_editar_sin_cambiar_contrasena(self):
        self.client.force_login(self.admin)
        url = reverse('usuario_editar', args=[self.tecnico.pk])
        r = self.client.post(url, {'username': 'tecnico', 'first_name': 'Luis', 'is_active': 'on',
                                   'roles': [Group.objects.get(name='Supervisor').pk]})
        self.assertRedirects(r, reverse('usuarios'))
        self.tecnico.refresh_from_db()
        self.assertEqual(self.tecnico.first_name, 'Luis')
        self.assertTrue(self.tecnico.check_password(CLAVE))
        self.assertTrue(User.objects.get(pk=self.tecnico.pk).has_perm('dispositivos.change_equipo'))
        # Desactivar a otro sí se puede.
        self.client.post(url, {'username': 'tecnico', 'roles': []})
        self.tecnico.refresh_from_db()
        self.assertFalse(self.tecnico.is_active)

    def test_no_se_puede_bloquear_a_si_mismo(self):
        self.client.force_login(self.admin)
        url = reverse('usuario_editar', args=[self.admin.pk])
        r = self.client.post(url, {'username': 'administrador', 'roles': [Group.objects.get(name='Administrador').pk]})
        self.assertContains(r, 'No podés desactivar tu propia cuenta')
        r = self.client.post(url, {'username': 'administrador', 'is_active': 'on',
                                   'roles': [Group.objects.get(name='Técnico').pk]})
        self.assertContains(r, 'No podés quitarte el acceso a Usuarios')
        self.admin.refresh_from_db()
        self.assertTrue(self.admin.is_active)
        self.assertTrue(self.admin.groups.filter(name='Administrador').exists())

    def test_superusuarios_solo_para_superusuarios(self):
        self.client.force_login(self.admin)
        self.assertNotContains(self.client.get(reverse('usuarios')), '>jefe<')
        self.assertEqual(self.client.get(reverse('usuario_editar', args=[self.jefe.pk])).status_code, 404)
        self.client.force_login(self.jefe)
        self.assertEqual(self.client.get(reverse('usuario_editar', args=[self.jefe.pk])).status_code, 200)

    def test_crear_y_editar_rol(self):
        self.client.force_login(self.admin)
        r = self.client.post(reverse('rol_nuevo'), {'name': 'Mesa de ayuda',
                                                    'permisos': ['dispositivos.view_equipo', 'auth.view_user']})
        self.assertRedirects(r, reverse('roles'))
        rol = Group.objects.get(name='Mesa de ayuda')
        self.assertEqual(sorted(rol.permissions.values_list('codename', flat=True)), ['view_equipo', 'view_user'])
        # Un permiso fuera del catálogo no se puede asignar desde el panel...
        r = self.client.post(reverse('rol_editar', args=[rol.pk]), {'name': 'Mesa de ayuda',
                                                                     'permisos': ['auth.delete_permission']})
        self.assertEqual(r.status_code, 200)
        self.assertFalse(rol.permissions.filter(codename='delete_permission').exists())
        # ...pero si el rol ya lo tenía, editarlo no lo borra.
        rol.permissions.add(Permission.objects.get(codename='delete_permission'))
        self.client.post(reverse('rol_editar', args=[rol.pk]), {'name': 'Mesa de ayuda',
                                                                 'permisos': ['dispositivos.view_cliente']})
        self.assertEqual(sorted(rol.permissions.values_list('codename', flat=True)), ['delete_permission', 'view_cliente'])
        self.assertContains(self.client.get(reverse('roles')), 'Mesa de ayuda')

    def test_mi_cuenta(self):
        self.client.force_login(self.tecnico)
        url = reverse('mi_cuenta')
        self.assertEqual(self.client.get(url).status_code, 200)
        r = self.client.post(url, {'old_password': 'mal', 'new_password1': 'Otra-clave-2027', 'new_password2': 'Otra-clave-2027'})
        self.assertEqual(r.status_code, 200)
        r = self.client.post(url, {'old_password': CLAVE, 'new_password1': 'Otra-clave-2027', 'new_password2': 'Otra-clave-2027'})
        self.assertRedirects(r, url)
        self.assertEqual(self.client.get(url).status_code, 200)  # la sesión sigue abierta
        self.tecnico.refresh_from_db()
        self.assertTrue(self.tecnico.check_password('Otra-clave-2027'))

    def test_eliminar_cliente(self):
        libre = Cliente.objects.create(nombre='Libre')
        ocupado = Cliente.objects.create(nombre='Ocupado')
        Equipo.objects.create(token_hash=b'\x21' * 32, codigo=123123123, cliente=ocupado)
        self.client.force_login(usuario('super', 'Supervisor'))
        self.assertEqual(self.client.post(reverse('client_delete', args=[libre.pk])).status_code, 403)
        self.client.force_login(self.admin)
        self.assertEqual(self.client.get(reverse('client_delete', args=[libre.pk])).status_code, 405)
        self.client.post(reverse('client_delete', args=[ocupado.pk]))
        self.client.post(reverse('client_delete', args=[libre.pk]))
        self.assertEqual(Cliente.objects.count(), 2)
        self.client.post(reverse('client_delete', args=[libre.pk]), {'confirmo': 'si'})
        self.assertEqual(list(Cliente.objects.values_list('nombre', flat=True)), ['Ocupado'])

    def test_paginas_del_panel(self):
        self.client.force_login(self.admin)
        for nombre in ('equipos', 'clients', 'versions', 'downloads', 'server_config', 'usuarios', 'roles',
                       'usuario_nuevo', 'rol_nuevo', 'mi_cuenta'):
            r = self.client.get(reverse(nombre))
            self.assertEqual(r.status_code, 200, nombre)
            self.assertNotContains(r, '/admin/')
        self.client.logout()
        r = self.client.get(reverse('ingresar'))
        self.assertContains(r, 'Iniciar sesión')
        self.assertContains(self.client.get(reverse('downloads')), 'Descargar la aplicación')


class VerClaveTests(TestCase):
    """Entrada 054: todos los campos de contraseña (ingreso incluido) cargan el botón para verla."""

    def test_ingreso_y_paginas_del_panel(self):
        self.assertContains(self.client.get(reverse('ingresar')), 'panel/ver-clave.js')
        self.client.force_login(User.objects.create_superuser('raiz54'))
        self.assertContains(self.client.get(reverse('usuarios')), 'panel/ver-clave.js')
