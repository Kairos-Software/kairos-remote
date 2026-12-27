"""API de los dispositivos: alta automática, señal, validación y límites."""
import hashlib
import json
import secrets

from django.conf import settings
from django.test import TestCase, override_settings
from django.urls import reverse
from django.utils import timezone

from dispositivos import servicios
from dispositivos.models import Cliente, Equipo

INVENTARIO = {'nombre_equipo': 'CAJA-01', 'sistema': 'windows', 'version_sistema': 'Windows 7 SP1',
              'arquitectura': 'x86', 'version_kairos': '0.1.0'}


def kairos(**cambios):
    return override_settings(KAIROS={**settings.KAIROS, **cambios})


class Base(TestCase):
    def enroll(self, token, datos=None, **extra):
        return self.client.post(reverse('api_enroll'), data=json.dumps(datos if datos is not None else INVENTARIO),
                                content_type='application/json', HTTP_AUTHORIZATION=f'Bearer {token}', **extra)

    def heartbeat(self, token, datos=None):
        return self.client.post(reverse('api_heartbeat'), data=json.dumps(datos or {}),
                                content_type='application/json', HTTP_AUTHORIZATION=f'Bearer {token}')


class AltaTests(Base):
    def test_alta_nueva_crea_equipo_con_id_de_9_cifras(self):
        token = secrets.token_hex(32)
        r = self.enroll(token)
        self.assertEqual(r.status_code, 201)
        datos = r.json()
        self.assertTrue(datos['nuevo'])
        self.assertTrue(100000000 <= datos['codigo'] <= 999999999)
        self.assertNotIn(datos['codigo'], servicios.CODIGOS_EXCLUIDOS)
        equipo = Equipo.objects.get(codigo=datos['codigo'])
        self.assertEqual(equipo.nombre_equipo, 'CAJA-01')
        self.assertEqual(equipo.arquitectura, 'x86')
        self.assertIsNone(equipo.cliente)  # aparece "Sin asignar"
        self.assertIsNotNone(equipo.ultima_senal)
        self.assertEqual(bytes(equipo.token_hash), hashlib.sha256(bytes.fromhex(token)).digest())
        self.assertEqual(r['Cache-Control'], 'no-store')

    def test_alta_repetida_devuelve_el_mismo_id(self):
        token = secrets.token_hex(32)
        primero = self.enroll(token).json()['codigo']
        r = self.enroll(token, {'version_kairos': '0.2.0'})
        self.assertEqual(r.status_code, 200)
        self.assertEqual(r.json(), {'codigo': primero, 'nuevo': False, 'intervalo': 30})
        self.assertEqual(Equipo.objects.count(), 1)
        self.assertEqual(Equipo.objects.get().version_kairos, '0.2.0')

    def test_tokens_distintos_reciben_ids_distintos(self):
        codigos = {self.enroll(secrets.token_hex(32)).json()['codigo'] for _ in range(25)}
        self.assertEqual(len(codigos), 25)

    def test_token_invalido(self):
        for cabecera in ['', 'Bearer ', f'Bearer {secrets.token_hex(31)}', f'Bearer {secrets.token_hex(32).upper()}',
                         f'Basic {secrets.token_hex(32)}', f'Bearer {secrets.token_hex(32)}x']:
            r = self.client.post(reverse('api_enroll'), data='{}', content_type='application/json',
                                 HTTP_AUTHORIZATION=cabecera)
            self.assertEqual(r.status_code, 401, cabecera)
        self.assertEqual(Equipo.objects.count(), 0)

    def test_cuerpos_invalidos(self):
        token = secrets.token_hex(32)
        casos = ['{no es json', '[1, 2]', '"texto"', json.dumps({'sistema': 'linux'}),
                 json.dumps({'arquitectura': 'mips'}), json.dumps({'nombre_equipo': 'x' * 129}),
                 json.dumps({'nombre_equipo': 'a\x00b'}), json.dumps({'version_kairos': 5})]
        for cuerpo in casos:
            r = self.client.post(reverse('api_enroll'), data=cuerpo, content_type='application/json',
                                 HTTP_AUTHORIZATION=f'Bearer {token}')
            self.assertEqual(r.status_code, 400, cuerpo)
        grande = json.dumps({'relleno': 'x' * (17 * 1024)})
        r = self.client.post(reverse('api_enroll'), data=grande, content_type='application/json',
                             HTTP_AUTHORIZATION=f'Bearer {token}')
        self.assertEqual(r.status_code, 413)
        self.assertEqual(Equipo.objects.count(), 0)

    def test_campos_desconocidos_se_ignoran(self):
        r = self.enroll(secrets.token_hex(32), {'codigo': 123456789, 'alias': 'impostor', 'nombre_equipo': 'PC'})
        self.assertEqual(r.status_code, 201)
        equipo = Equipo.objects.get()
        self.assertNotEqual(equipo.codigo, 123456789)
        self.assertEqual(equipo.alias, '')

    def test_solo_post(self):
        self.assertEqual(self.client.get(reverse('api_enroll')).status_code, 405)
        self.assertEqual(self.client.get(reverse('api_heartbeat')).status_code, 405)

    @kairos(CLAVE_ALTA='clave-del-instalador')
    def test_clave_de_alta(self):
        token = secrets.token_hex(32)
        self.assertEqual(self.enroll(token).status_code, 403)
        self.assertEqual(self.enroll(token, HTTP_X_KAIROS_ALTA='otra').status_code, 403)
        self.assertEqual(self.enroll(token, HTTP_X_KAIROS_ALTA='clave-del-instalador').status_code, 201)

    @kairos(ALTAS_POR_HORA_IP=3)
    def test_limite_de_altas_por_ip(self):
        estados = [self.enroll(secrets.token_hex(32)).status_code for _ in range(5)]
        self.assertEqual(estados, [201, 201, 201, 429, 429])
        self.assertEqual(Equipo.objects.count(), 3)

    def test_equipo_dado_de_baja_no_vuelve_solo(self):
        token = secrets.token_hex(32)
        codigo = self.enroll(token).json()['codigo']
        Equipo.objects.filter(codigo=codigo).update(baja=timezone.now())
        self.assertEqual(self.enroll(token).status_code, 403)
        self.assertEqual(self.heartbeat(token).status_code, 403)
        self.assertEqual(Equipo.objects.count(), 1)


class ColisionTests(TestCase):
    def test_colision_de_codigo_se_reintenta(self):
        ocupado = Equipo.objects.create(token_hash=b'\x01' * 32, codigo=111111111)
        candidatos = iter([ocupado.codigo, ocupado.codigo, 222222222])
        equipo, nuevo = servicios.alta(secrets.token_bytes(32), {}, '127.0.0.1', generar=lambda: next(candidatos))
        self.assertTrue(nuevo)
        self.assertEqual(equipo.codigo, 222222222)

    def test_sin_codigo_disponible(self):
        Equipo.objects.create(token_hash=b'\x02' * 32, codigo=333333333)
        with self.assertRaises(servicios.SinCodigoDisponible):
            servicios.alta(secrets.token_bytes(32), {}, '127.0.0.1', generar=lambda: 333333333)
        self.assertEqual(Equipo.objects.count(), 1)

    def test_generador_excluye_codigos_de_ejemplo(self):
        for _ in range(2000):
            codigo = servicios.generar_codigo()
            self.assertTrue(100000000 <= codigo <= 999999999)
            self.assertNotIn(codigo, servicios.CODIGOS_EXCLUIDOS)


class SenalTests(Base):
    def test_senal_actualiza_presencia_e_inventario_sin_tocar_datos_manuales(self):
        token = secrets.token_hex(32)
        codigo = self.enroll(token).json()['codigo']
        cliente = Cliente.objects.create(nombre='Farmacia Centro')
        hace_rato = timezone.now() - timezone.timedelta(hours=2)
        Equipo.objects.filter(codigo=codigo).update(alias='Caja 2', cliente=cliente, ultima_senal=hace_rato)
        r = self.heartbeat(token, {'version_kairos': '0.3.0', 'nombre_equipo': 'CAJA-02'})
        self.assertEqual(r.status_code, 200)
        self.assertEqual(r.json()['codigo'], codigo)
        equipo = Equipo.objects.get(codigo=codigo)
        self.assertGreater(equipo.ultima_senal, hace_rato)
        self.assertEqual((equipo.version_kairos, equipo.nombre_equipo), ('0.3.0', 'CAJA-02'))
        self.assertEqual((equipo.alias, equipo.cliente), ('Caja 2', cliente))
        self.assertTrue(equipo.en_linea)

    def test_conocer_el_id_no_alcanza(self):
        codigo = self.enroll(secrets.token_hex(32)).json()['codigo']
        r = self.heartbeat(secrets.token_hex(32), {'codigo': codigo})
        self.assertEqual(r.status_code, 403)
        self.assertEqual(r.json()['error'], 'equipo_desconocido')

    def test_senal_valida_el_cuerpo(self):
        token = secrets.token_hex(32)
        self.enroll(token)
        self.assertEqual(self.heartbeat(token, {'sistema': 'otro'}).status_code, 400)

    @kairos(SENALES_POR_MINUTO_IP=2)
    def test_limite_de_senales(self):
        token = secrets.token_hex(32)
        self.enroll(token)
        self.assertEqual([self.heartbeat(token).status_code for _ in range(3)], [200, 200, 429])


class SaludTests(TestCase):
    def test_salud(self):
        r = self.client.get(reverse('salud'))
        self.assertEqual((r.status_code, r.json()), (200, {'estado': 'ok'}))
