"""Ensayo de actualización desde 0006 en un esquema transitorio de la base de pruebas."""
from django.contrib.auth.models import Group
from django.db import connection
from django.db.migrations.executor import MigrationExecutor
from django.test import TestCase

from dispositivos.models import Cliente, Equipo


class UpgradeTests(TestCase):
    def test_existing_data(self):
        with connection.cursor() as cursor:
            cursor.execute('CREATE SCHEMA ensayo_clientes')
            cursor.execute('SET LOCAL search_path TO ensayo_clientes')
            old = [('dispositivos', '0006_hardware_y_relay')]
            executor = MigrationExecutor(connection)
            executor.migrate(old)
            apps = executor.loader.project_state(old).apps
            clients = apps.get_model('dispositivos', 'Cliente').objects
            person = clients.create(nombre='Paz, Eva', notas='conservar')
            clients.create(nombre='Farmacia Centro')
            apps.get_model('dispositivos', 'Equipo').objects.create(
                cliente=person, token_hash=b'Z'*32, codigo=321123456)
            apps.get_model('auth', 'Group').objects.create(name='Administrador')
            # El alta de los datos de ejemplo y los ALTER comparten la transacción de TestCase.
            cursor.execute('SET CONSTRAINTS ALL IMMEDIATE')
            MigrationExecutor(connection).migrate([('dispositivos', '0008_numeros_permisos_y_reserva')])
            cursor.execute('INSERT INTO dispositivos_codigos_retirados VALUES (321123457)')
            MigrationExecutor(connection).migrate([('dispositivos', '0009_presencia_y_liberacion_ids')])
            cursor.execute('SELECT count(*) FROM dispositivos_codigos_retirados')
            self.assertEqual(cursor.fetchone()[0], 0)
            # Entrada 048: el vínculo creado al iniciar sesión pasa a «sesión iniciada» y el equipo queda sin agregar.
            step = [('dispositivos', '0010_secciones_panel')]
            MigrationExecutor(connection).migrate(step)
            state = MigrationExecutor(connection).loader.project_state(step).apps
            user = state.get_model('auth', 'User').objects.create(username='ensayo')
            state.get_model('dispositivos', 'Equipo').objects.update(cuenta=user)
            MigrationExecutor(connection).migrate([('dispositivos', '0011_sesion_cuenta')])
            self.assertEqual(list(Equipo.objects.values_list('cuenta_id', 'sesion_cuenta_id')), [(None, user.pk)])
            # Entrada 051: los clientes existentes quedan sin dueño (solo los ven los administradores).
            # Hasta la última migración: el resto de la prueba usa los modelos actuales.
            ultima = MigrationExecutor(connection)
            ultima.migrate(ultima.loader.graph.leaf_nodes('dispositivos'))
            self.assertFalse(Cliente.objects.filter(propietario__isnull=False).exists())
            client = Equipo.objects.get().cliente
            # Incluso una reserva residual ya no debe impedir el alta.
            cursor.execute('INSERT INTO dispositivos_codigos_retirados VALUES (321123457)')
            Equipo.objects.create(token_hash=b'Y'*32, codigo=321123457)
            self.assertEqual((client.apellido, client.nombre, client.notas), ('Paz', 'Eva', 'conservar'))
            self.assertTrue(Cliente.objects.filter(apellido='Farmacia Centro', nombre='', pais='Argentina').exists())
            self.assertEqual(Cliente.objects.filter(numero__range=(100000, 999999)).values('numero').distinct().count(), 2)
            admin = Group.objects.get(name='Administrador')
            self.assertTrue(admin.permissions.filter(codename='ver_contrasenas').exists())
            self.assertTrue(admin.permissions.filter(codename='delete_equipo').exists())
