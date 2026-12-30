"""Entrada 051: cada usuario ve solo sus equipos (los agregados a su cuenta), sus clientes y sus sesiones.
Un administrador (superusuario o rol Administrador) ve todo, como en la app."""
import uuid

from django.contrib.auth.models import Group, Permission, User
from django.test import TestCase
from django.urls import reverse
from django.utils import timezone

from dispositivos import alcance
from dispositivos.models import Cliente, Equipo
from relay.models import Sesion


class AlcanceTests(TestCase):
    @classmethod
    def setUpTestData(cls):
        # Un rol con todos los permisos de equipos y clientes, pero que no es Administrador.
        cls.rol = Group.objects.create(name='Técnico completo')
        cls.rol.permissions.set(Permission.objects.filter(
            content_type__app_label__in=['dispositivos', 'relay'],
            codename__in=['view_equipo', 'change_equipo', 'delete_equipo', 'dar_baja_equipo', 'ver_contrasenas',
                          'view_cliente', 'add_cliente', 'change_cliente', 'delete_cliente', 'view_sesion',
                          'gestionar_ids']))
        cls.ana = User.objects.create_user('ana')
        cls.beto = User.objects.create_user('beto')
        for u in (cls.ana, cls.beto):
            u.groups.add(cls.rol)
        cls.admin = User.objects.create_user('jefa')
        cls.admin.groups.add(Group.objects.get(name='Administrador'))
        cls.cli_ana = Cliente.objects.create(nombre='Cliente de Ana', propietario=cls.ana)
        cls.cli_beto = Cliente.objects.create(nombre='Cliente de Beto', propietario=cls.beto)
        cls.sin_dueno = Cliente.objects.create(nombre='Cliente viejo')
        ahora = timezone.now()
        cls.eq_ana = Equipo.objects.create(token_hash=b'\x61' * 32, codigo=611000001, nombre_equipo='PC-ANA',
                                           cuenta=cls.ana, cliente=cls.cli_ana, ultima_senal=ahora)
        cls.eq_beto = Equipo.objects.create(token_hash=b'\x62' * 32, codigo=622000002, nombre_equipo='PC-BETO',
                                            cuenta=cls.beto, cliente=cls.cli_beto, ultima_senal=ahora)
        cls.eq_suelto = Equipo.objects.create(token_hash=b'\x63' * 32, codigo=633000003, nombre_equipo='SUELTO',
                                              sesion_cuenta=cls.ana)  # sesión iniciada no alcanza
        Sesion.objects.create(id=uuid.uuid4(), tecnico=cls.eq_beto, receptor=cls.eq_suelto, codigo_destino=633000003,
                              permisos_pedidos=1, estado='finalizada', solicitada=ahora, finalizada=ahora)

    def test_es_admin(self):
        self.assertFalse(alcance.es_admin(self.ana))
        self.assertTrue(alcance.es_admin(self.admin))
        self.assertTrue(alcance.es_admin(User.objects.create_superuser('raiz')))

    def test_equipos_solo_los_de_su_cuenta(self):
        self.client.force_login(self.ana)
        r = self.client.get(reverse('equipos'))
        self.assertEqual({e.codigo for e in r.context['pagina']}, {611000001})
        self.assertEqual(r.context['contadores']['registrados'], 1)
        self.assertNotContains(r, 'Mis equipos')  # el filtro sobra: ya ve solo los suyos
        self.assertEqual({e.codigo for e in self.client.get(reverse('equipos'), {'q': '622'}).context['pagina']}, set())
        for eq in (self.eq_beto, self.eq_suelto):
            self.assertEqual(self.client.get(reverse('ficha', args=[eq.pk])).status_code, 404)
            self.assertEqual(self.client.post(reverse('reveal', args=[eq.pk]), {'tipo': 'usuario'}).status_code, 404)
            self.assertEqual(self.client.post(reverse('cambiar_baja', args=[eq.pk]), {'confirmo': 'si'}).status_code, 404)
            self.assertEqual(self.client.post(reverse('equipment_delete', args=[eq.pk]), {'confirmo': 'si'}).status_code, 404)
        self.assertTrue(Equipo.objects.filter(pk=self.eq_beto.pk, baja__isnull=True).exists())
        self.assertEqual(self.client.get(reverse('ficha', args=[self.eq_ana.pk])).status_code, 200)
        # Por lote, un ID ajeno invalida toda la selección.
        self.client.post(reverse('equipment_action'), {'accion': 'desactivar', 'ids': [self.eq_ana.pk, self.eq_beto.pk]})
        self.assertFalse(Equipo.objects.filter(baja__isnull=False).exists())

    def test_clientes_solo_los_suyos(self):
        self.client.force_login(self.ana)
        r = self.client.get(reverse('clients'))
        self.assertEqual([c.pk for c in r.context['clients']], [self.cli_ana.pk])
        self.assertNotContains(r, 'sin dueño')
        for c in (self.cli_beto, self.sin_dueno):
            self.assertEqual(self.client.get(reverse('client_edit', args=[c.pk])).status_code, 404)
            self.assertEqual(self.client.post(reverse('client_delete', args=[c.pk]), {'confirmo': 'si'}).status_code, 404)
        self.client.post(reverse('client_action'), {'accion': 'eliminar', 'confirmo': 'si', 'ids': [self.cli_beto.pk]})
        self.assertTrue(Cliente.objects.filter(pk=self.cli_beto.pk).exists())
        # El cliente nuevo queda a su nombre; no puede elegir dueño.
        self.assertNotContains(self.client.get(reverse('clients')), 'Usuario dueño')
        self.client.post(reverse('clients'), {'nombre': 'Nuevo de Ana', 'propietario': self.beto.pk})
        self.assertEqual(Cliente.objects.get(nombre='Nuevo de Ana').propietario, self.ana)
        # Al asignar cliente a su equipo solo puede usar los suyos.
        ficha = reverse('ficha', args=[self.eq_ana.pk])
        self.assertEqual(self.client.post(ficha, {'cliente': self.cli_beto.pk}).status_code, 200)
        self.client.post(reverse('equipment_action'), {'accion': 'asignar', 'cliente': self.cli_beto.pk,
                                                       'ids': [self.eq_ana.pk]})
        self.eq_ana.refresh_from_db()
        self.assertEqual(self.eq_ana.cliente, self.cli_ana)

    def test_cuenta_solo_la_propia(self):
        self.client.force_login(self.ana)
        url = reverse('equipment_action')
        self.client.post(url, {'accion': 'agregar_cuenta', 'cuenta': self.beto.pk, 'ids': [self.eq_ana.pk]})
        self.eq_ana.refresh_from_db()
        self.assertEqual(self.eq_ana.cuenta, self.ana)
        page = self.client.get(reverse('ficha', args=[self.eq_ana.pk]))
        self.assertNotContains(page, f'<option value="{self.beto.pk}"')
        self.client.post(url, {'accion': 'quitar_cuenta', 'ids': [self.eq_ana.pk]})
        self.eq_ana.refresh_from_db()
        self.assertIsNone(self.eq_ana.cuenta)  # lo quitó: deja de verlo
        self.assertEqual(self.client.get(reverse('ficha', args=[self.eq_ana.pk])).status_code, 404)

    def test_sesiones_y_gestor(self):
        self.client.force_login(self.ana)
        self.assertEqual(self.client.get(reverse('sesiones')).context['pagina'].paginator.count, 0)
        self.client.force_login(self.beto)
        self.assertEqual(self.client.get(reverse('sesiones')).context['pagina'].paginator.count, 1)
        self.assertEqual(self.client.get(reverse('gestor_ids')).status_code, 403)  # sección solo de administradores
        self.client.force_login(self.admin)
        self.assertEqual(self.client.get(reverse('sesiones')).context['pagina'].paginator.count, 1)
        self.assertEqual(self.client.get(reverse('gestor_ids')).context['pagina'].paginator.count, 3)

    def test_administrador_ve_todo_y_elige_dueno(self):
        self.client.force_login(self.admin)
        r = self.client.get(reverse('equipos'))
        self.assertEqual({e.codigo for e in r.context['pagina']}, {611000001, 622000002, 633000003})
        r = self.client.get(reverse('clients'))
        self.assertEqual(len(r.context['clients']), 3)
        self.assertContains(r, 'sin dueño')
        self.assertContains(r, 'Usuario dueño')
        self.client.post(reverse('client_edit', args=[self.sin_dueno.pk]),
                         {'nombre': 'Cliente viejo', 'propietario': self.beto.pk})
        self.sin_dueno.refresh_from_db()
        self.assertEqual(self.sin_dueno.propietario, self.beto)
        self.client.post(reverse('clients'), {'nombre': 'De la jefa'})
        self.assertEqual(Cliente.objects.get(nombre='De la jefa').propietario, self.admin)  # por omisión, quien lo crea
        self.assertEqual(self.client.get(reverse('ficha', args=[self.eq_beto.pk])).status_code, 200)
