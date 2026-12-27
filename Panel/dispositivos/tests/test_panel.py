"""Panel web: ingreso, permisos por rol, contadores, búsqueda, filtros, ficha y bajas."""
from django.contrib.auth.models import Group, User
from django.test import TestCase
from django.urls import reverse
from django.utils import timezone

from dispositivos.models import Cliente, Equipo


def usuario(nombre, rol=None):
    u = User.objects.create_user(nombre, password='clave-de-prueba-123')
    if rol:
        u.groups.add(Group.objects.get(name=rol))
    return u


class PanelTests(TestCase):
    @classmethod
    def setUpTestData(cls):
        ahora = timezone.now()
        cls.cliente = Cliente.objects.create(nombre='Farmacia Centro')
        cls.otro = Cliente.objects.create(nombre='Óptica Norte')
        cls.caja = Equipo.objects.create(token_hash=b'\x11' * 32, codigo=123456789, nombre_equipo='CAJA-01',
                                         alias='Caja principal', sistema='windows', ultima_senal=ahora,
                                         cliente=cls.cliente)
        cls.server = Equipo.objects.create(token_hash=b'\x12' * 32, codigo=987654321, nombre_equipo='SERVIDOR',
                                           sistema='windows', ultima_senal=ahora)
        cls.viejo = Equipo.objects.create(token_hash=b'\x13' * 32, codigo=555000111, nombre_equipo='TABLET',
                                          sistema='android', ultima_senal=ahora - timezone.timedelta(days=2),
                                          cliente=cls.otro)
        cls.baja = Equipo.objects.create(token_hash=b'\x14' * 32, codigo=444000222, nombre_equipo='RETIRADO',
                                         baja=ahora)
        cls.tecnico = usuario('tecnico', 'Técnico')
        cls.supervisor = usuario('supervisor', 'Supervisor')
        cls.admin = usuario('administrador', 'Administrador')
        cls.sin_rol = usuario('sinrol')

    def listar(self, **filtros):
        self.client.force_login(self.tecnico)
        r = self.client.get(reverse('equipos'), filtros)
        self.assertEqual(r.status_code, 200)
        return {e.codigo for e in r.context['pagina']}

    def test_requiere_ingreso(self):
        r = self.client.get(reverse('equipos'))
        self.assertRedirects(r, f"{reverse('ingresar')}?next={reverse('equipos')}")
        self.assertEqual(self.client.get(reverse('ficha', args=[self.caja.pk])).status_code, 302)

    def test_ingreso_con_usuario_y_contrasena(self):
        self.assertEqual(self.client.get(reverse('ingresar')).status_code, 200)
        r = self.client.post(reverse('ingresar'), {'username': 'tecnico', 'password': 'clave-de-prueba-123'})
        self.assertRedirects(r, reverse('equipos'))
        self.client.logout()
        r = self.client.post(reverse('ingresar'), {'username': 'tecnico', 'password': 'mal'})
        self.assertContains(r, 'Usuario o contraseña incorrectos')

    def test_sin_permiso_403(self):
        self.client.force_login(self.sin_rol)
        self.assertEqual(self.client.get(reverse('equipos')).status_code, 403)
        self.assertEqual(self.client.get(reverse('ficha', args=[self.caja.pk])).status_code, 403)

    def test_contadores_y_lista_sin_bajas(self):
        self.client.force_login(self.tecnico)
        r = self.client.get(reverse('equipos'))
        self.assertEqual(r.context['contadores'], {'registrados': 3, 'en_linea': 2, 'sin_cliente': 1})
        self.assertEqual({e.codigo for e in r.context['pagina']}, {123456789, 987654321, 555000111})
        self.assertContains(r, '123 456 789')

    def test_busqueda(self):
        self.assertEqual(self.listar(q='caja principal'), {123456789})
        self.assertEqual(self.listar(q='servidor'), {987654321})
        self.assertEqual(self.listar(q='óptica'), {555000111})
        self.assertEqual(self.listar(q='123 456 789'), {123456789})
        self.assertEqual(self.listar(q='9876'), {987654321})
        self.assertEqual(self.listar(q='no-existe'), set())

    def test_filtros(self):
        self.assertEqual(self.listar(estado='en_linea'), {123456789, 987654321})
        self.assertEqual(self.listar(estado='sin_conexion'), {555000111})
        self.assertEqual(self.listar(estado='sin_cliente'), {987654321})
        self.assertEqual(self.listar(cliente=self.cliente.pk), {123456789})
        self.assertEqual(self.listar(cliente=self.otro.pk, estado='en_linea'), set())

    def test_ficha_y_edicion_segun_rol(self):
        url = reverse('ficha', args=[self.server.pk])
        self.client.force_login(self.tecnico)
        self.assertEqual(self.client.get(url).status_code, 200)
        self.assertEqual(self.client.post(url, {'alias': 'X', 'cliente': self.cliente.pk}).status_code, 403)
        self.client.force_login(self.supervisor)
        r = self.client.post(url, {'alias': 'Servidor central', 'cliente': self.cliente.pk, 'codigo': '111111111'})
        self.assertRedirects(r, url)
        self.server.refresh_from_db()
        self.assertEqual((self.server.alias, self.server.cliente, self.server.codigo),
                         ('Servidor central', self.cliente, 987654321))

    def test_baja_y_reactivacion(self):
        url = reverse('cambiar_baja', args=[self.viejo.pk])
        self.client.force_login(self.supervisor)
        self.assertEqual(self.client.post(url, {'confirmo': 'si'}).status_code, 403)
        self.client.force_login(self.admin)
        self.client.post(url, {})
        self.viejo.refresh_from_db()
        self.assertIsNone(self.viejo.baja)  # sin confirmación no cambia
        self.client.post(url, {'confirmo': 'si'})
        self.viejo.refresh_from_db()
        self.assertIsNotNone(self.viejo.baja)
        self.client.post(url, {'confirmo': 'si'})
        self.viejo.refresh_from_db()
        self.assertIsNone(self.viejo.baja)
        self.assertEqual(self.viejo.codigo, 555000111)
        self.assertEqual(self.client.get(url).status_code, 405)

    def test_lista_vacia_explica_el_alta_automatica(self):
        Equipo.objects.update(baja=timezone.now())
        self.client.force_login(self.tecnico)
        self.assertContains(self.client.get(reverse('equipos')), 'Aparecen solos')
