"""Pantalla Sesiones: permisos por rol, contadores, filtros y comando manage.py relay."""
import uuid

from django.contrib.auth.models import Group, User
from django.core.management import CommandError, call_command
from django.test import TestCase, TransactionTestCase, override_settings
from django.urls import reverse
from django.utils import timezone

from dispositivos.models import Equipo
from relay.models import Sesion


class SesionesPanelTests(TestCase):
    @classmethod
    def setUpTestData(cls):
        ahora = timezone.now()
        cls.tecnico_eq = Equipo.objects.create(token_hash=b'\x21' * 32, codigo=111222333, nombre_equipo='SOPORTE')
        cls.caja = Equipo.objects.create(token_hash=b'\x22' * 32, codigo=123456789, nombre_equipo='CAJA-01')
        Sesion.objects.create(id=uuid.uuid4(), tecnico=cls.tecnico_eq, receptor=cls.caja, codigo_destino=123456789,
                              permisos_pedidos=1, permisos_concedidos=1, estado='finalizada', solicitada=ahora,
                              aceptada=ahora, finalizada=ahora + timezone.timedelta(minutes=12), fin_por='tecnico')
        Sesion.objects.create(id=uuid.uuid4(), tecnico=cls.tecnico_eq, receptor=cls.caja, codigo_destino=123456789,
                              permisos_pedidos=1, estado='activa', solicitada=ahora, aceptada=ahora)
        Sesion.objects.create(id=uuid.uuid4(), tecnico=cls.tecnico_eq, codigo_destino=555666777,
                              permisos_pedidos=1, estado='rechazada', solicitada=ahora, finalizada=ahora,
                              fin_por='receptor')
        cls.usuario = User.objects.create_user('tecnico', password='clave-de-prueba-123')
        cls.usuario.groups.add(Group.objects.get(name='Técnico'))
        cls.sin_rol = User.objects.create_user('sinrol', password='clave-de-prueba-123')
        # Entrada 051: ve las sesiones de los equipos de su cuenta (acá, el técnico).
        Equipo.objects.filter(pk=cls.tecnico_eq.pk).update(cuenta=cls.usuario)

    def test_solo_sesiones_de_sus_equipos(self):
        otro = User.objects.create_user('otro', password='clave-de-prueba-123')
        otro.groups.add(Group.objects.get(name='Técnico'))
        self.client.force_login(otro)
        r = self.client.get(reverse('sesiones'))
        self.assertEqual(r.context['pagina'].paginator.count, 0)
        self.assertEqual(r.context['contadores'], {'activas': 0, 'hoy': 0, 'aceptadas': 0, 'rechazadas': 0})
        Equipo.objects.filter(pk=self.caja.pk).update(cuenta=otro)  # el equipo asistido es suyo: ve esas dos
        self.assertEqual(self.client.get(reverse('sesiones')).context['pagina'].paginator.count, 2)

    def test_roles_iniciales_ven_sesiones(self):
        for rol in ['Técnico', 'Supervisor', 'Administrador']:
            self.assertTrue(Group.objects.get(name=rol).permissions.filter(codename='view_sesion').exists(), rol)

    def test_permisos(self):
        r = self.client.get(reverse('sesiones'))
        self.assertEqual(r.status_code, 302)
        self.client.force_login(self.sin_rol)
        self.assertEqual(self.client.get(reverse('sesiones')).status_code, 403)

    def test_listado_y_contadores(self):
        self.client.force_login(self.usuario)
        r = self.client.get(reverse('sesiones'))
        self.assertEqual(r.status_code, 200)
        self.assertEqual(r.context['contadores'], {'activas': 1, 'hoy': 3, 'aceptadas': 2, 'rechazadas': 1})
        self.assertContains(r, '12 min<')
        self.assertContains(r, '555 666 777')
        self.assertContains(r, 'href="/sesiones/"')  # el menú muestra Sesiones

    def test_filtros(self):
        self.client.force_login(self.usuario)
        self.assertEqual(self.client.get(reverse('sesiones'), {'estado': 'activa'}).context['pagina'].paginator.count, 1)
        self.assertEqual(self.client.get(reverse('sesiones'), {'q': '555 666'}).context['pagina'].paginator.count, 1)
        self.assertEqual(self.client.get(reverse('sesiones'), {'q': '111'}).context['pagina'].paginator.count, 3)
        r = self.client.get(reverse('sesiones'), {'estado': 'inventado', 'q': "<script>'"})
        self.assertEqual((r.context['estado'], r.context['q'], r.context['pagina'].paginator.count), ('', '', 3))


class ComandoRelayTests(TestCase):
    def test_sin_certificado_solo_en_este_equipo(self):
        with self.assertRaisesMessage(CommandError, 'solo arranca en 127.0.0.1'):
            call_command('relay', escuchar='0.0.0.0')
        with override_settings(PRODUCCION=True), self.assertRaisesMessage(CommandError, 'fuera de producción'):
            call_command('relay', escuchar='127.0.0.1')

    def test_registro_informativo_tambien_en_produccion(self):
        import logging
        from relay.management.commands.relay import configurar_registro
        logging.getLogger('kairos.relay').setLevel(logging.NOTSET)
        configurar_registro()
        self.assertTrue(logging.getLogger('kairos.relay').isEnabledFor(logging.INFO))

    def test_argumentos_invalidos(self):
        with self.assertRaisesMessage(CommandError, 'juntos'):
            call_command('relay', certificado='a.pem')
        with self.assertRaisesMessage(CommandError, 'Puerto'):
            call_command('relay', puerto=70000)
        with self.assertRaisesMessage(CommandError, 'No se pudo cargar'):
            call_command('relay', certificado='no-existe.pem', clave='no-existe.key')


class BaseDatosSinTransaccionTests(TransactionTestCase):
    """Como en el servidor: sin transacción abierta, renovando la conexión en cada llamada."""

    def test_funciones_del_relay(self):
        from relay import basedatos
        from dispositivos.servicios import hash_token
        tecnico = Equipo.objects.create(token_hash=hash_token(b'\x31' * 32), codigo=111222333, nombre_equipo='SOPORTE')
        Equipo.objects.create(token_hash=hash_token(b'\x32' * 32), codigo=123456789, nombre_equipo='CAJA')
        self.assertEqual(basedatos.autenticar(b'\x31' * 32).codigo, 111222333)
        self.assertIsNone(basedatos.autenticar(b'\x39' * 32))
        receptor = basedatos.buscar_codigo(123456789)
        sesion = b'\x05' * 16
        self.assertTrue(basedatos.crear_sesion(sesion, tecnico.id, receptor.id, 123456789, 1, 'solicitada', '127.0.0.1'))
        self.assertFalse(basedatos.crear_sesion(sesion, tecnico.id, receptor.id, 123456789, 1, 'solicitada', None))
        basedatos.aceptar_sesion(sesion, 1)
        self.assertEqual(basedatos.cerrar_abiertas(), 1)
        self.assertEqual(Sesion.objects.get().estado, 'cortada')


class DuracionTests(TestCase):
    def test_textos(self):
        ahora = timezone.now()
        s = Sesion(aceptada=ahora, finalizada=ahora + timezone.timedelta(seconds=29))
        self.assertEqual(s.duracion_texto, '29 s')
        s.finalizada = ahora + timezone.timedelta(minutes=65)
        self.assertEqual(s.duracion_texto, '1 h 05 min')
        self.assertEqual(Sesion().duracion_texto, '')
