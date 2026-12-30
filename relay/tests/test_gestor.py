"""Gestor de IDs (entrada 032): solo Administradores, contadores, filtros, configuración y ficha."""
import uuid

from django.contrib.auth.models import Group, User
from django.test import TestCase
from django.urls import reverse
from django.utils import timezone

from dispositivos.models import Equipo, ServerConfig
from relay import basedatos
from relay.models import Sesion

GB = 1024 ** 3


class GestorIdsTests(TestCase):
    @classmethod
    def setUpTestData(cls):
        ahora = timezone.now()
        cls.caja = Equipo.objects.create(
            token_hash=b'\x41' * 32, codigo=123456789, nombre_equipo='CAJA-01', sistema='windows',
            fabricante='Dell Inc.', modelo='OptiPlex', usuario_actual='Caja', usuarios=['Caja', 'Soporte'],
            procesador='Intel Core i5', memoria='8192 MiB', relay_conectado=ahora,
            discos=[{'modelo': 'Samsung SSD', 'bus': 'SATA', 'capacidad': 256 * GB,
                     'particiones': [{'unidad': 'C:', 'etiqueta': 'Sistema', 'sistema_archivos': 'NTFS',
                                      'total': 200 * GB, 'libre': 50 * GB}]}])
        cls.soporte = Equipo.objects.create(token_hash=b'\x42' * 32, codigo=111222333, nombre_equipo='SOPORTE',
                                            relay_conectado=ahora)
        cls.movil = Equipo.objects.create(token_hash=b'\x43' * 32, codigo=555666777, nombre_equipo='SM-A515F',
                                          sistema='android', fabricante='samsung')
        Equipo.objects.create(token_hash=b'\x44' * 32, codigo=444555666, nombre_equipo='VIEJO', baja=ahora)
        Sesion.objects.create(id=uuid.uuid4(), tecnico=cls.soporte, receptor=cls.caja, codigo_destino=123456789,
                              permisos_pedidos=1, estado='activa', solicitada=ahora, aceptada=ahora)
        cls.admin = User.objects.create_user('admin', password='clave-de-prueba-123')
        cls.admin.groups.add(Group.objects.get(name='Administrador'))
        cls.tecnico = User.objects.create_user('tecnico', password='clave-de-prueba-123')
        cls.tecnico.groups.add(Group.objects.get(name='Técnico'))

    def contar(self, **filtros):
        return self.client.get(reverse('gestor_ids'), filtros).context['pagina'].paginator.count

    def test_solo_administradores(self):
        self.assertTrue(Group.objects.get(name='Administrador').permissions.filter(codename='gestionar_ids').exists())
        self.assertFalse(Group.objects.get(name='Técnico').permissions.filter(codename='gestionar_ids').exists())
        self.client.force_login(self.tecnico)
        self.assertEqual(self.client.get(reverse('gestor_ids')).status_code, 403)
        self.assertNotContains(self.client.get(reverse('equipos')), 'Gestor de IDs')
        self.client.force_login(self.admin)
        self.assertContains(self.client.get(reverse('equipos')), 'Gestor de IDs')

    def test_listado_contadores_y_estado(self):
        self.client.force_login(self.admin)
        r = self.client.get(reverse('gestor_ids'))
        self.assertEqual(r.status_code, 200)
        self.assertEqual(r.context['contadores'], {'registrados': 3, 'conectados': 2, 'en_sesion': 2, 'baja': 1})
        self.assertContains(r, 'asistido por 111 222 333')
        self.assertContains(r, 'asiste a 123 456 789')
        self.assertContains(r, '200 GB')
        self.assertContains(r, '75% usado')
        self.assertContains(r, 'No disponible en Android')
        self.assertFalse(r.context['relay_en_linea'])
        primeros = sorted(e.codigo for e in list(r.context['pagina'])[:2])
        self.assertEqual(primeros, [111222333, 123456789])  # primero los que están en sesión

    def test_filtros(self):
        self.client.force_login(self.admin)
        self.assertEqual(self.contar(estado='conectado'), 2)
        self.assertEqual(self.contar(estado='desconectado'), 1)
        self.assertEqual(self.contar(estado='baja'), 1)
        self.assertEqual(self.contar(estado='en_sesion'), 2)
        self.assertEqual(self.contar(sistema='android'), 1)
        self.assertEqual(self.contar(q='Caja'), 1)       # alias o usuario que ejecuta la app
        self.assertEqual(self.contar(q='123 456'), 1)    # ID con espacios
        self.assertEqual(self.contar(q='dell'), 1)
        self.assertEqual(self.contar(estado='raro', sistema='raro'), 4)

    def test_configuracion_del_relay(self):
        self.client.force_login(self.admin)
        r = self.client.post(reverse('gestor_ids'), {'relay_espera_respuesta': 5, 'relay_solicitudes_minuto': 10})
        self.assertEqual(r.status_code, 200)
        self.assertIn('relay_espera_respuesta', r.context['formulario'].errors)
        r = self.client.post(reverse('gestor_ids'), {'relay_espera_respuesta': 45, 'relay_solicitudes_minuto': 3})
        self.assertRedirects(r, reverse('gestor_ids'))
        c = ServerConfig.objects.get(pk=1)
        self.assertEqual((c.relay_espera_respuesta, c.relay_solicitudes_minuto, c.relay_acepta_sesiones), (45, 3, False))
        # El relay la lee con su señal de vida, y desde ese momento figura en funcionamiento.
        self.assertEqual(basedatos.senal_relay(timezone.now()), basedatos.ConfigRelay(45, 3, False))
        self.assertTrue(self.client.get(reverse('gestor_ids')).context['relay_en_linea'])
        self.client.force_login(self.tecnico)
        self.assertEqual(self.client.post(reverse('gestor_ids'), {'relay_espera_respuesta': 60}).status_code, 403)

    def test_ficha_discos_para_todos_usuarios_solo_administradores(self):
        self.client.force_login(self.admin)
        r = self.client.get(reverse('ficha', args=[self.caja.pk]))
        self.assertContains(r, 'Samsung SSD')
        self.assertContains(r, '50,0 GB libres de 200 GB')
        self.assertContains(r, 'Ejecuta la app')
        self.assertContains(r, 'Soporte')
        self.client.force_login(self.tecnico)
        self.assertEqual(self.client.get(reverse('ficha', args=[self.caja.pk])).status_code, 404)  # entrada 051
        Equipo.objects.filter(pk=self.caja.pk).update(cuenta=self.tecnico)
        r = self.client.get(reverse('ficha', args=[self.caja.pk]))
        self.assertContains(r, 'Samsung SSD')
        self.assertContains(r, 'Tu cuenta no tiene acceso a los usuarios de este equipo')
        self.assertNotContains(r, 'Ejecuta la app')

    def test_filtro_tamano(self):
        from dispositivos.templatetags.kairos import porcentaje_usado, tamano
        self.assertEqual(tamano(0), '—')
        self.assertEqual(tamano(512), '512 B')
        self.assertEqual(tamano(1536 * 1024 ** 2), '1,5 GB')
        self.assertEqual(tamano(256 * GB), '256 GB')
        self.assertEqual(tamano('x'), '—')
        self.assertEqual(porcentaje_usado({'total': 100, 'libre': 25}), 75)
        self.assertEqual(porcentaje_usado({'total': 0}), 0)
