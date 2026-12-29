"""Presencia continua y batería opcional en el alta y en cada señal."""
import secrets
from unittest.mock import patch

from django.utils import timezone

from dispositivos.models import Equipo
from .test_api import Base, kairos


class PresenceTests(Base):
    def setUp(self):
        self.token = secrets.token_hex(32)

    def test_battery_omission_and_null(self):
        self.assertEqual(self.enroll(self.token, {'bateria': 0, 'cargando': False}).status_code, 201)
        device = Equipo.objects.get()
        self.assertEqual(device.bateria, 0)
        self.assertIs(device.cargando, False)
        self.assertEqual(self.heartbeat(self.token, {'bateria': 100, 'cargando': True}).status_code, 200)
        self.enroll(self.token, {})
        device.refresh_from_db()
        self.assertEqual(device.bateria, 100)
        self.assertIs(device.cargando, True)
        self.heartbeat(self.token, {'bateria': None, 'cargando': None})
        device.refresh_from_db()
        self.assertIsNone(device.bateria)
        self.assertIsNone(device.cargando)

    def test_invalid_fields(self):
        self.enroll(self.token, {'bateria': 25})
        for field, invalid in [('bateria', (-1, 101, 10.0, '45', True, False, [])),
                               ('cargando', (0, 1, 'true', {}, []))]:
            for value in invalid:
                for send in (self.enroll, self.heartbeat):
                    with self.subTest(field=field, value=value, endpoint=send.__name__):
                        response = send(self.token, {field: value})
                        self.assertEqual(response.status_code, 400)
                        self.assertEqual(response.json(), {'error': 'campo_invalido:' + field})
        self.assertEqual(Equipo.objects.get().bateria, 25)

    @kairos(ONLINE_SEGUNDOS=45)
    def test_start_boundary_reconnect_and_missing_signal(self):
        now = timezone.now()
        with patch('dispositivos.servicios.timezone.now', return_value=now) as clock:
            self.enroll(self.token)
            device = Equipo.objects.get()
            self.assertEqual(device.en_linea_desde, now)
            clock.return_value += timezone.timedelta(seconds=45)
            self.heartbeat(self.token)
            device.refresh_from_db()
            self.assertEqual(device.en_linea_desde, now)
            self.assertEqual(device.ultima_senal, clock.return_value)
            clock.return_value += timezone.timedelta(seconds=46)
            self.enroll(self.token)
            device.refresh_from_db()
            self.assertEqual(device.en_linea_desde, clock.return_value)
            for field in ('ultima_senal', 'en_linea_desde'):
                Equipo.objects.update(**{field: None})
                clock.return_value += timezone.timedelta(seconds=1)
                self.heartbeat(self.token)
                device.refresh_from_db()
                self.assertEqual(device.en_linea_desde, clock.return_value)
