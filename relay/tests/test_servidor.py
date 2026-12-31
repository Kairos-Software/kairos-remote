"""Relay de punta a punta: servidor real en 127.0.0.1 y clientes que hablan el protocolo por la red."""
import asyncio
import os

from django.test import TestCase
from django.utils import timezone

from dispositivos.models import Equipo
from dispositivos.servicios import hash_token
from relay import protocolo as p
from relay.models import Sesion
from relay.protocolo import Cierre, Rechazo, Tipo
from relay.servidor import Relay

TOKEN_TECNICO = b'\x01' * 32
TOKEN_CAJA = b'\x02' * 32
TOKEN_OTRO = b'\x03' * 32
TOKEN_BAJA = b'\x04' * 32


class Cliente:
    def __init__(self, reader, writer):
        self.r = reader
        self.w = writer

    @classmethod
    async def abrir(cls, puerto):
        r, w = await asyncio.open_connection('127.0.0.1', puerto)
        return cls(r, w)

    def enviar(self, tipo, carga=b''):
        self.w.write(p.trama(tipo, carga))

    def enviar_crudo(self, datos):
        self.w.write(datos)

    async def recibir(self, espera=3):
        cabecera = await asyncio.wait_for(self.r.readexactly(p.CABECERA), espera)
        tipo, n = p.leer_cabecera(cabecera)
        return tipo, await asyncio.wait_for(self.r.readexactly(n), espera)

    async def nada(self, espera=0.3):
        """True si no llega nada en ese plazo."""
        try:
            await asyncio.wait_for(self.r.readexactly(1), espera)
        except asyncio.TimeoutError:
            return True
        return False

    async def cortado(self, espera=3):
        try:
            return await asyncio.wait_for(self.r.read(), espera) == b''
        except ConnectionError:
            return True

    def cerrar(self):
        self.w.close()


class BaseRelay(TestCase):
    """Equipos y clientes compartidos por las pruebas de sesiones, control y flujo."""
    @classmethod
    def setUpTestData(cls):
        ahora = timezone.now()
        cls.tecnico = Equipo.objects.create(token_hash=hash_token(TOKEN_TECNICO), codigo=111222333,
                                            nombre_equipo='SOPORTE-01')
        cls.caja = Equipo.objects.create(token_hash=hash_token(TOKEN_CAJA), codigo=123456789,
                                         nombre_equipo='CAJA-01', alias='Caja principal')
        cls.otro = Equipo.objects.create(token_hash=hash_token(TOKEN_OTRO), codigo=987654321, nombre_equipo='OTRO')
        cls.baja = Equipo.objects.create(token_hash=hash_token(TOKEN_BAJA), codigo=444555666, nombre_equipo='VIEJO',
                                         baja=ahora)

    async def iniciar(self, **opciones):
        self.relay = Relay(**opciones)
        self.servidor = await asyncio.start_server(self.relay.atender, '127.0.0.1', 0)
        self.puerto = self.servidor.sockets[0].getsockname()[1]
        self.clientes = []

    async def terminar(self):
        for c in self.clientes:
            c.cerrar()
        self.servidor.close()
        await asyncio.sleep(0.05)
        for tarea in list(self.relay.tareas):
            tarea.cancel()

    async def presentar(self, token, capabilities=0):
        c = await Cliente.abrir(self.puerto)
        self.clientes.append(c)
        c.enviar(Tipo.HELLO, p.hello(token, '0.1.0', capabilities=capabilities))
        tipo, carga = await c.recibir()
        self.assertEqual(tipo, Tipo.WELCOME)
        return c, p.leer_welcome(carga)[0]

    async def pedir(self, tecnico, destino, permisos=p.PERM_VER, nombre='Nombre falso', funciones=0):
        sesion = os.urandom(16)
        tecnico.enviar(Tipo.SESSION_REQUEST, p.solicitud(sesion, destino, permisos, nombre, funciones=funciones))
        return sesion

    async def sesion_bd(self, sesion):
        import uuid
        return await Sesion.objects.select_related('tecnico', 'receptor').aget(id=uuid.UUID(bytes=sesion))


class RelayTests(BaseRelay):
    # ---- presentación ------------------------------------------------------------------

    async def test_presentacion_y_ping(self):
        await self.iniciar()
        c, codigo = await self.presentar(TOKEN_CAJA)
        self.assertEqual(codigo, 123456789)
        c.enviar(Tipo.PING)
        self.assertEqual(await c.recibir(), (Tipo.PING, b''))
        await self.terminar()

    async def test_presentaciones_rechazadas_cortan_sin_responder(self):
        await self.iniciar()
        casos = [
            p.trama(Tipo.HELLO, p.hello(b'\x09' * 32)),        # token desconocido
            p.trama(Tipo.HELLO, p.hello(TOKEN_BAJA)),          # equipo dado de baja
            p.trama(Tipo.HELLO, p.hello(TOKEN_CAJA, version=2)),
            p.trama(Tipo.PING),                                 # sin presentarse
            p.trama(Tipo.SESSION_REQUEST, p.solicitud(b'\x01' * 16, 123456789, 1, '')),
            b'GET / HTTP/1.1\r\nHost: x\r\n\r\n',
            p.cabecera(Tipo.HELLO, 5000) + b'\x00' * 5000,      # demasiado grande
            p.cabecera(Tipo.VIDEO, 100),
        ]
        for datos in casos:
            with self.subTest(datos=datos[:12]):
                c = await Cliente.abrir(self.puerto)
                self.clientes.append(c)
                c.enviar_crudo(datos)
                self.assertTrue(await c.cortado())
        await self.terminar()

    async def test_presentacion_lenta_se_corta(self):
        await self.iniciar(espera_hello=0.2)
        c = await Cliente.abrir(self.puerto)
        self.clientes.append(c)
        c.enviar_crudo(b'KR\x01')
        self.assertTrue(await c.cortado())
        await self.terminar()

    async def test_ip_con_muchos_fallos_se_bloquea(self):
        await self.iniciar(fallos_por_minuto_ip=3)
        for _ in range(3):
            c = await Cliente.abrir(self.puerto)
            self.clientes.append(c)
            c.enviar(Tipo.HELLO, p.hello(b'\x09' * 32))
            self.assertTrue(await c.cortado())
        # Ahora ni siquiera un token válido se atiende desde esa IP durante un minuto.
        c = await Cliente.abrir(self.puerto)
        self.clientes.append(c)
        c.enviar(Tipo.HELLO, p.hello(TOKEN_CAJA))
        self.assertTrue(await c.cortado())
        await self.terminar()

    async def test_reconexion_reemplaza_la_anterior(self):
        await self.iniciar()
        vieja, _ = await self.presentar(TOKEN_CAJA)
        nueva, _ = await self.presentar(TOKEN_CAJA)
        self.assertTrue(await vieja.cortado())
        nueva.enviar(Tipo.PING)
        self.assertEqual((await nueva.recibir())[0], Tipo.PING)
        await self.terminar()

    # ---- sesiones ----------------------------------------------------------------------

    async def test_sesion_completa(self):
        await self.iniciar()
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        caja, _ = await self.presentar(TOKEN_CAJA)
        sesion = await self.pedir(tecnico, 123456789, p.PERM_VER | p.PERM_CONTROL, 'Soy el banco')

        tipo, carga = await caja.recibir()
        self.assertEqual(tipo, Tipo.SESSION_REQUEST)
        _, destino, permisos, nombre, _, funciones = p.leer_solicitud(carga)
        self.assertEqual(funciones, 0)
        # El nombre que mandó el técnico no llega: el relay pone su ID verificado.
        self.assertEqual((destino, permisos, nombre), (123456789, 3, '111 222 333 · SOPORTE-01'))
        self.assertEqual((await self.sesion_bd(sesion)).estado, 'solicitada')

        # Video antes de aceptar: no se reenvía.
        caja.enviar(Tipo.VIDEO, p.video(sesion, 0, 640, 480, True, b'temprano'))
        self.assertTrue(await tecnico.nada())

        # Concede más de lo pedido: solo vale la intersección.
        caja.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sesion, p.PERM_TODOS))
        tipo, carga = await tecnico.recibir()
        self.assertEqual((tipo, p.leer_aceptacion(carga)),
                         (Tipo.SESSION_ACCEPT, (sesion, 3, p.Plataforma.SIN_INDICAR, 0)))

        fotograma = p.video(sesion, 1, 640, 480, True, b'\x10' * 50000)
        caja.enviar(Tipo.VIDEO, fotograma)
        self.assertEqual(await tecnico.recibir(), (Tipo.VIDEO, fotograma))
        # El técnico no puede mandar video al equipo asistido.
        tecnico.enviar(Tipo.VIDEO, p.video(sesion, 1, 640, 480, True, b'x'))
        self.assertTrue(await caja.nada())

        tecnico.enviar(Tipo.CLOSE, p.cierre(sesion, Cierre.USUARIO))
        tipo, carga = await caja.recibir()
        self.assertEqual((tipo, p.leer_cierre(carga)), (Tipo.CLOSE, (sesion, Cierre.USUARIO)))
        await asyncio.sleep(0.05)
        s = await self.sesion_bd(sesion)
        self.assertEqual((s.estado, s.fin_por, s.permisos_pedidos, s.permisos_concedidos), ('finalizada', 'tecnico', 3, 3))
        self.assertEqual((s.tecnico.codigo, s.receptor.codigo, s.codigo_destino), (111222333, 123456789, 123456789))
        self.assertIsNotNone(s.aceptada)
        self.assertIsNotNone(s.finalizada)
        self.assertEqual(s.ip_tecnico, '127.0.0.1')

        # Video tardío de una sesión terminada: se ignora sin cortar a nadie.
        caja.enviar(Tipo.VIDEO, fotograma)
        caja.enviar(Tipo.PING)
        self.assertEqual((await caja.recibir())[0], Tipo.PING)
        self.assertTrue(await tecnico.nada())
        await self.terminar()

    async def test_rechazo(self):
        await self.iniciar()
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        caja, _ = await self.presentar(TOKEN_CAJA)
        sesion = await self.pedir(tecnico, 123456789)
        await caja.recibir()
        caja.enviar(Tipo.SESSION_REJECT, p.rechazo(sesion, Rechazo.SIN_RESPUESTA))  # motivo no permitido
        tipo, carga = await tecnico.recibir()
        self.assertEqual((tipo, p.leer_rechazo(carga)), (Tipo.SESSION_REJECT, (sesion, Rechazo.RECHAZADA)))
        await asyncio.sleep(0.05)
        s = await self.sesion_bd(sesion)
        self.assertEqual((s.estado, s.fin_por, s.aceptada), ('rechazada', 'receptor', None))
        await self.terminar()

    async def test_sin_respuesta_vence(self):
        await self.iniciar(espera_respuesta=0.3)
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        caja, _ = await self.presentar(TOKEN_CAJA)
        sesion = await self.pedir(tecnico, 123456789)
        await caja.recibir()
        tipo, carga = await tecnico.recibir()
        self.assertEqual((tipo, p.leer_rechazo(carga)), (Tipo.SESSION_REJECT, (sesion, Rechazo.SIN_RESPUESTA)))
        tipo, carga = await caja.recibir()
        self.assertEqual((tipo, p.leer_cierre(carga)[0]), (Tipo.CLOSE, sesion))
        # Aceptar tarde no sirve.
        caja.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sesion, 1))
        self.assertTrue(await tecnico.nada())
        await asyncio.sleep(0.05)
        self.assertEqual((await self.sesion_bd(sesion)).estado, 'sin_respuesta')
        await self.terminar()

    async def test_destino_no_conectado_inexistente_o_propio(self):
        await self.iniciar()
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        for destino, guarda in [(987654321, True), (555555555, False), (444555666, False), (111222333, False)]:
            with self.subTest(destino=destino):
                sesion = await self.pedir(tecnico, destino)
                tipo, carga = await tecnico.recibir()
                motivo = Rechazo.SIN_MOTIVO if destino == 111222333 else Rechazo.NO_CONECTADO
                self.assertEqual((tipo, p.leer_rechazo(carga)), (Tipo.SESSION_REJECT, (sesion, motivo)))
                existe = await Sesion.objects.filter(codigo_destino=destino).aexists()
                self.assertEqual(existe, guarda)
        s = await Sesion.objects.aget(codigo_destino=987654321)
        self.assertEqual((s.estado, s.fin_por), ('no_disponible', 'servidor'))
        await self.terminar()

    async def test_equipo_ocupado_y_tecnico_ocupado(self):
        await self.iniciar()
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        caja, _ = await self.presentar(TOKEN_CAJA)
        otro, _ = await self.presentar(TOKEN_OTRO)
        primera = await self.pedir(tecnico, 123456789)
        await caja.recibir()
        segunda = await self.pedir(otro, 123456789)
        tipo, carga = await otro.recibir()
        self.assertEqual(p.leer_rechazo(carga), (segunda, Rechazo.OCUPADO))
        tercera = await self.pedir(tecnico, 987654321)  # el técnico ya tiene una sesión abierta
        tipo, carga = await tecnico.recibir()
        self.assertEqual(p.leer_rechazo(carga), (tercera, Rechazo.OCUPADO))
        self.assertTrue(await caja.nada())
        self.assertEqual((await self.sesion_bd(segunda)).estado, 'ocupado')
        self.assertEqual((await self.sesion_bd(primera)).estado, 'solicitada')
        await self.terminar()

    async def test_identificador_repetido_no_pisa_otra_sesion(self):
        await self.iniciar()
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        caja, _ = await self.presentar(TOKEN_CAJA)
        sesion = await self.pedir(tecnico, 123456789)
        await caja.recibir()
        caja.enviar(Tipo.SESSION_REJECT, p.rechazo(sesion, Rechazo.RECHAZADA))
        await tecnico.recibir()
        tecnico.enviar(Tipo.SESSION_REQUEST, p.solicitud(sesion, 123456789, 1, ''))
        tipo, carga = await tecnico.recibir()
        self.assertEqual(p.leer_rechazo(carga), (sesion, Rechazo.SIN_MOTIVO))
        self.assertTrue(await caja.nada())
        self.assertEqual((await self.sesion_bd(sesion)).estado, 'rechazada')
        await self.terminar()

    async def test_mensajes_ajenos_se_ignoran(self):
        await self.iniciar()
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        caja, _ = await self.presentar(TOKEN_CAJA)
        otro, _ = await self.presentar(TOKEN_OTRO)
        sesion = await self.pedir(tecnico, 123456789)
        await caja.recibir()
        # Un tercero intenta aceptar, mandar video y cerrar una sesión que no es suya.
        otro.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sesion, 1))
        otro.enviar(Tipo.VIDEO, p.video(sesion, 1, 640, 480, True, b'x'))
        otro.enviar(Tipo.CLOSE, p.cierre(sesion, 1))
        # El propio técnico tampoco puede aceptar en nombre del equipo asistido.
        tecnico.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sesion, 1))
        self.assertTrue(await tecnico.nada())
        self.assertTrue(await caja.nada())
        self.assertEqual((await self.sesion_bd(sesion)).estado, 'solicitada')
        await self.terminar()

    async def test_tecnico_cancela_antes_de_la_respuesta(self):
        await self.iniciar()
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        caja, _ = await self.presentar(TOKEN_CAJA)
        sesion = await self.pedir(tecnico, 123456789)
        await caja.recibir()
        tecnico.enviar(Tipo.CLOSE, p.cierre(sesion, Cierre.USUARIO))
        tipo, carga = await caja.recibir()
        self.assertEqual((tipo, p.leer_cierre(carga)[0]), (Tipo.CLOSE, sesion))
        await asyncio.sleep(0.05)
        self.assertEqual((await self.sesion_bd(sesion)).estado, 'cancelada')
        await self.terminar()

    async def test_corte_de_red_durante_la_sesion(self):
        await self.iniciar()
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        caja, _ = await self.presentar(TOKEN_CAJA)
        sesion = await self.pedir(tecnico, 123456789)
        await caja.recibir()
        caja.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sesion, 1))
        await tecnico.recibir()
        caja.cerrar()
        tipo, carga = await tecnico.recibir()
        self.assertEqual((tipo, p.leer_cierre(carga)), (Tipo.CLOSE, (sesion, Cierre.ERROR)))
        await asyncio.sleep(0.05)
        s = await self.sesion_bd(sesion)
        self.assertEqual((s.estado, s.fin_por), ('cortada', 'receptor'))
        # El técnico sigue conectado y puede pedir otra sesión.
        tecnico.enviar(Tipo.PING)
        self.assertEqual((await tecnico.recibir())[0], Tipo.PING)
        await self.terminar()

    async def test_limite_de_solicitudes(self):
        await self.iniciar(solicitudes_por_minuto=2)
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        for i in range(3):
            sesion = await self.pedir(tecnico, 555555555)
            tipo, carga = await tecnico.recibir()
            esperado = Rechazo.SIN_MOTIVO if i == 2 else Rechazo.NO_CONECTADO
            self.assertEqual(p.leer_rechazo(carga), (sesion, esperado))
        await self.terminar()

    async def test_trama_mal_formada_corta_solo_a_quien_la_envia(self):
        await self.iniciar()
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        caja, _ = await self.presentar(TOKEN_CAJA)
        sesion = await self.pedir(tecnico, 123456789)
        await caja.recibir()
        caja.enviar(Tipo.SESSION_ACCEPT, b'\xff\xff')
        self.assertTrue(await caja.cortado())
        tipo, carga = await tecnico.recibir()
        self.assertEqual(p.leer_rechazo(carga), (sesion, Rechazo.NO_CONECTADO))
        await self.terminar()


    # ---- Gestor de IDs (entrada 032) ---------------------------------------------------

    async def test_conexion_queda_registrada_y_se_borra(self):
        await self.iniciar()
        caja, _ = await self.presentar(TOKEN_CAJA)
        await asyncio.sleep(0.05)
        e = await Equipo.objects.aget(codigo=123456789)
        self.assertIsNotNone(e.relay_conectado)
        self.assertEqual(e.relay_ip, '127.0.0.1')
        caja.cerrar()
        await asyncio.sleep(0.2)
        e = await Equipo.objects.aget(codigo=123456789)
        self.assertIsNone(e.relay_conectado)
        await self.terminar()

    async def test_sesiones_nuevas_apagadas_desde_el_panel(self):
        from relay.basedatos import ConfigRelay
        await self.iniciar()
        self.relay.aplicar(ConfigRelay(espera_respuesta=30, solicitudes_minuto=5, acepta_sesiones=False))
        self.assertEqual((self.relay.espera_respuesta, self.relay.solicitudes_por_minuto), (30, 5))
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        caja, _ = await self.presentar(TOKEN_CAJA)
        sesion = await self.pedir(tecnico, 123456789)
        tipo, carga = await tecnico.recibir()
        self.assertEqual(p.leer_rechazo(carga), (sesion, Rechazo.BLOQUEADO))
        self.assertTrue(await caja.nada())
        await self.terminar()
