"""Entrada 056: la ficha del equipo muestra el historial de asistencias (sesiones aceptadas) con la nota del técnico."""
import uuid
from datetime import timedelta

from django.contrib.auth.models import User
from django.test import TestCase
from django.urls import reverse
from django.utils import timezone

from dispositivos.models import Equipo
from relay.models import Sesion


class AsistenciasTests(TestCase):
    @classmethod
    def setUpTestData(cls):
        ahora = timezone.now()
        cls.tecnico = Equipo.objects.create(token_hash=b'\x71' * 32, codigo=711000001, nombre_equipo='SOPORTE-01')
        cls.caja = Equipo.objects.create(token_hash=b'\x72' * 32, codigo=722000002, nombre_equipo='PC COBRANZAS')
        cls.otra = Equipo.objects.create(token_hash=b'\x73' * 32, codigo=733000003, nombre_equipo='OTRA')
        Sesion.objects.create(id=uuid.uuid4(), tecnico=cls.tecnico, receptor=cls.caja, codigo_destino=722000002,
                              permisos_pedidos=3, permisos_concedidos=3, estado='finalizada',
                              solicitada=ahora - timedelta(minutes=20), aceptada=ahora - timedelta(minutes=19),
                              finalizada=ahora, nota='[Impresora]\nSe reinstaló el controlador.',
                              ajustes_remotos=[{'hora': '2026-12-31T18:10:00', 'ajustes': ['calidad']}])
        Sesion.objects.create(id=uuid.uuid4(), tecnico=cls.tecnico, receptor=cls.caja, codigo_destino=722000002,
                              permisos_pedidos=3, estado='rechazada', solicitada=ahora)  # no aceptada: no cuenta
        Sesion.objects.create(id=uuid.uuid4(), tecnico=cls.tecnico, receptor=cls.otra, codigo_destino=733000003,
                              permisos_pedidos=3, estado='finalizada', solicitada=ahora, aceptada=ahora,
                              nota='De otro equipo')

    def test_historial_en_la_ficha(self):
        self.client.force_login(User.objects.create_superuser('raiz56'))
        r = self.client.get(reverse('ficha', args=[self.caja.pk]))
        self.assertEqual(len(r.context['asistencias']), 1)
        for texto in ('Historial de asistencias', '[Impresora]', 'Se reinstaló el controlador.', 'SOPORTE-01',
                      'Ajustes cambiados: calidad'):
            self.assertContains(r, texto)
        self.assertNotContains(r, 'De otro equipo')

    def test_sin_permiso_de_sesiones_no_se_muestra(self):
        from django.contrib.auth.models import Group, Permission
        rol = Group.objects.create(name='Solo equipos')
        rol.permissions.set(Permission.objects.filter(codename__in=['view_equipo']))
        usuario = User.objects.create_user('solo-equipos')
        usuario.groups.add(rol)
        self.caja.cuenta = usuario
        self.caja.save(update_fields=['cuenta'])
        self.client.force_login(usuario)
        r = self.client.get(reverse('ficha', args=[self.caja.pk]))
        self.assertEqual(r.status_code, 200)
        self.assertIsNone(r.context['asistencias'])
        self.assertNotContains(r, 'Historial de asistencias')
