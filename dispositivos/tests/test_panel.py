"""Panel web: ingreso, permisos por rol, contadores, búsqueda, filtros, ficha y bajas."""
from unittest.mock import patch

from django.test import SimpleTestCase

from django.contrib.auth.models import Group, User
from django.test import TestCase
from django.urls import reverse
from django.utils import timezone

from dispositivos.models import Cliente, Equipo
from dispositivos.templatetags.kairos import online_duration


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
        # Entrada 051: quien no es administrador ve solo los equipos de su cuenta y los clientes que creó.
        Equipo.objects.update(cuenta=cls.tecnico)
        Cliente.objects.update(propietario=cls.tecnico)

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

    def test_online_duration(self):
        now = timezone.now()
        with patch('dispositivos.templatetags.kairos.timezone.now', return_value=now):
            for days, text in [(1, '1 día'), (2, '2 días'), (30, '1 mes'), (120, '4 meses'),
                               (365, '1 año'), (730, '2 años')]:
                self.assertEqual(online_duration(now - timezone.timedelta(days=days)), 'hace ' + text)
            for seconds, text in [(-5, '0 s'), (10, '10 s'), (125, '2 min'), (10800, '3 h')]:
                self.assertEqual(online_duration(now - timezone.timedelta(seconds=seconds)), 'hace ' + text)
            for invalid in (None, 'ayer', 0, timezone.make_naive(now)):
                self.assertEqual(online_duration(invalid), '')

    def test_presence_on_list_and_sheet(self):
        self.client.force_login(self.tecnico)
        now = timezone.now()
        device = Equipo.objects.filter(pk=self.caja.pk)
        device.update(en_linea_desde=now - timezone.timedelta(hours=3), ultima_senal=now, bateria=0, cargando=True)
        urls = [reverse('equipos'), reverse('ficha', args=[self.caja.pk])]
        for url in urls:
            page = self.client.get(url)
            self.assertContains(page, 'En línea hace 3 h')
            self.assertContains(page, 'Batería 0% · cargando')
            self.assertContains(page, 'data-copiar="123456789"')
            self.assertContains(page, 'role="status" aria-live="polite"')
        device.update(ultima_senal=now - timezone.timedelta(days=1), bateria=None, cargando=None)
        for url in urls:
            page = self.client.get(url)
            self.assertNotContains(page, 'En línea hace')
            self.assertNotContains(page, 'Batería ')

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
        self.assertEqual(self.client.get(url).status_code, 404)  # no está en su cuenta
        Equipo.objects.filter(pk=self.server.pk).update(cuenta=self.supervisor)
        propio = Cliente.objects.create(nombre='Cliente del supervisor', propietario=self.supervisor)
        r = self.client.post(url, {'alias': 'Servidor central', 'cliente': self.cliente.pk})
        self.assertEqual(r.status_code, 200)  # un cliente ajeno no se puede elegir
        r = self.client.post(url, {'alias': 'Servidor central', 'cliente': propio.pk, 'codigo': '111111111'})
        self.assertRedirects(r, url)
        self.server.refresh_from_db()
        self.assertEqual((self.server.alias, self.server.cliente, self.server.codigo),
                         ('Servidor central', propio, 987654321))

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


class SistemaLegibleTests(SimpleTestCase):
    """Entrada 042: Android informa solo «16»; el panel muestra «Android 16»."""

    def test_android_y_windows(self):
        from dispositivos.models import Equipo
        self.assertEqual(Equipo(sistema='android', version_sistema='16').sistema_legible, 'Android 16')
        self.assertEqual(Equipo(sistema='android', version_sistema='Android 14').sistema_legible, 'Android 14')
        self.assertEqual(Equipo(sistema='windows', version_sistema='Windows 10 (10.0.19044)').sistema_legible,
                         'Windows 10 (10.0.19044)')
        self.assertEqual(Equipo(sistema='android', version_sistema='').sistema_legible, 'Android')
