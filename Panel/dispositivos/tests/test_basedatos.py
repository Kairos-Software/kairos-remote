"""Garantías de la base de datos (PostgreSQL): IDs inmutables y bajas lógicas."""
from django.db import DatabaseError, IntegrityError, transaction
from django.test import TestCase

from dispositivos.models import Equipo


class InmutabilidadTests(TestCase):
    def setUp(self):
        self.equipo = Equipo.objects.create(token_hash=b'\x05' * 32, codigo=555555555)

    def test_el_codigo_no_cambia(self):
        with self.assertRaises(DatabaseError), transaction.atomic():
            Equipo.objects.filter(pk=self.equipo.pk).update(codigo=555555556)

    def test_la_identidad_no_cambia(self):
        with self.assertRaises(DatabaseError), transaction.atomic():
            Equipo.objects.filter(pk=self.equipo.pk).update(token_hash=b'\x06' * 32)

    def test_las_filas_no_se_borran(self):
        with self.assertRaises(DatabaseError), transaction.atomic():
            Equipo.objects.filter(pk=self.equipo.pk).delete()
        self.assertTrue(Equipo.objects.filter(pk=self.equipo.pk).exists())

    def test_datos_manuales_si_cambian(self):
        Equipo.objects.filter(pk=self.equipo.pk).update(alias='Caja 1')
        self.assertEqual(Equipo.objects.get(pk=self.equipo.pk).alias, 'Caja 1')

    def test_codigo_de_9_cifras_y_unico(self):
        with self.assertRaises(IntegrityError), transaction.atomic():
            Equipo.objects.create(token_hash=b'\x07' * 32, codigo=12345)
        with self.assertRaises(IntegrityError), transaction.atomic():
            Equipo.objects.create(token_hash=b'\x08' * 32, codigo=555555555)
        with self.assertRaises(IntegrityError), transaction.atomic():
            Equipo.objects.create(token_hash=b'\x05' * 32, codigo=666666666)
