from uuid import uuid4

from django.contrib.auth import get_user_model
from django.test import TestCase
from django.utils import timezone

from dispositivos.models import Equipo
from dispositivos.servicios import hash_token
from relay.models import Sesion


class NoteTests(TestCase):
    url = '/api/v1/sesiones/nota'
    token, other = 'ab' * 32, 'bc' * 32  # solo pruebas

    def setUp(self):
        self.tech, self.peer = [
            Equipo.objects.create(codigo=123456789 + i, token_hash=hash_token(bytes.fromhex(token)))
            for i, token in enumerate((self.token, self.other))]
        self.session = Sesion.objects.create(
            pk=uuid4(), tecnico=self.tech, receptor=self.peer, codigo_destino=self.peer.codigo,
            permisos_pedidos=15, solicitada=timezone.now(), aceptada=timezone.now(),
            finalizada=timezone.now(), estado='finalizada')
        self.data = {'sesion': str(self.session.pk), 'nota': 'Probé <script> & reinicié\nOK'}

    def post(self, data, token=None):
        return self.client.post(self.url, data, content_type='application/json',
                                HTTP_AUTHORIZATION='Bearer ' + (token or self.token))

    def test_save_and_escape(self):
        self.assertEqual(self.post(self.data).json(), {'codigo': self.tech.codigo})
        self.session.refresh_from_db()
        self.assertEqual(self.session.nota, self.data['nota'])
        self.client.force_login(get_user_model().objects.create_superuser('notas', password='solo-prueba'))
        self.assertContains(self.client.get('/sesiones/'), 'Probé &lt;script&gt; &amp; reinicié<br>OK')
        self.assertEqual(self.post(dict(self.data, nota='á' * 2000)).status_code, 200)

    def test_only_technician(self):
        self.assertEqual(self.client.get(self.url).status_code, 405)
        self.assertEqual(self.client.post(self.url).status_code, 401)
        self.assertEqual(self.post(self.data, 'de' * 32).status_code, 401)
        self.assertEqual(self.post(self.data, self.other).status_code, 404)
        self.assertEqual(self.post(dict(self.data, sesion=str(uuid4()))).status_code, 404)
        Sesion.objects.update(aceptada=None)
        self.assertEqual(self.post(self.data).status_code, 404)
        Equipo.objects.filter(pk=self.tech.pk).update(baja=timezone.now())
        self.assertEqual(self.post(self.data).status_code, 403)
        self.session.refresh_from_db()
        self.assertFalse(self.session.nota)

    def test_invalid(self):
        for data in [[], {}, 'xxx', dict(self.data, extra=True), dict(self.data, sesion='x'),
                     dict(self.data, sesion=3), *(dict(self.data, nota=n) for n in
                     (' ', 'x' * 2001, None, 4, 'a\0b', '\ud800'))]:
            self.assertEqual(self.post(data).status_code, 400, repr(data))
        self.assertEqual(self.post('x' * 17000).status_code, 413)
