"""Migración de grupos preexistentes en un esquema aislado de la base de pruebas."""
from django.db import connection
from django.db.migrations.executor import MigrationExecutor
from django.test import TestCase

from dispositivos.models import PanelVisibility


class PanelUpgradeTests(TestCase):
    def test_existing_groups(self):
        with connection.cursor() as cursor:
            cursor.execute('CREATE SCHEMA ensayo_panel')
            cursor.execute('SET LOCAL search_path TO ensayo_panel')
            previous = [('dispositivos', '0009_presencia_y_liberacion_ids')]
            executor = MigrationExecutor(connection)
            executor.migrate(previous)
            groups = executor.loader.project_state(previous).apps.get_model('auth', 'Group')
            for name in ('Administrador', 'Técnico', 'Mesa de ayuda'):
                groups.objects.create(name=name)
            cursor.execute('SET CONSTRAINTS ALL IMMEDIATE')
            MigrationExecutor(connection).migrate([('dispositivos', '0010_secciones_panel')])
            rows = dict(PanelVisibility.objects.values_list('group__name', 'sections'))
            common = ['equipos', 'clientes', 'sesiones', 'descargas']
            self.assertEqual(rows, {
                'Administrador': common + ['gestor', 'versiones', 'configuracion', 'usuarios', 'roles'],
                'Técnico': common, 'Mesa de ayuda': common,
            })
