"""Negociación del acuse de video y del cursor, compatibilidad y límites del relay."""
from unittest.mock import patch

from relay import protocolo as p
from relay.protocolo import Tipo
from relay.servidor import MAX_CONTROL
from relay.tests.test_servidor import BaseRelay, TOKEN_CAJA, TOKEN_OTRO, TOKEN_TECNICO


class FlujoRelayTests(BaseRelay):
    async def solicitar(self, pedidas=1):
        await self.iniciar()
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        caja, destino = await self.presentar(TOKEN_CAJA)
        sesion = await self.pedir(tecnico, destino, funciones=pedidas)
        tipo, carga = await caja.recibir()
        self.assertEqual(tipo, Tipo.SESSION_REQUEST)
        # Verificar los bits en la red antes de que el lector descarte los desconocidos.
        self.assertEqual(p.campos(carga).get(6, (0, 0)), (0, pedidas & p.FUNCIONES_CONOCIDAS))
        self.assertEqual(self.relay.sesiones[sesion].funciones, 0)
        return tecnico, caja, sesion

    async def aceptar(self, tecnico, caja, sesion, aceptadas, esperadas):
        caja.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sesion, p.PERM_VER, funciones=aceptadas))
        tipo, carga = await tecnico.recibir()
        self.assertEqual(tipo, Tipo.SESSION_ACCEPT)
        self.assertEqual(carga, p.aceptacion(sesion, p.PERM_VER, funciones=esperadas))
        self.assertEqual(self.relay.sesiones[sesion].funciones, esperadas)

    async def comprobar_ping(self, cliente):
        # El relay ya procesó los mensajes anteriores de este cliente al contestar su PING.
        cliente.enviar(Tipo.PING)
        self.assertEqual(await cliente.recibir(), (Tipo.PING, b''))

    async def comprobar_descarte(self, tecnico, caja, sesion):
        tecnico.enviar(Tipo.VIDEO_ACK, p.video_ack(sesion, 1))
        await self.comprobar_ping(tecnico)
        caja.enviar(Tipo.CURSOR, p.cursor(sesion, 2, 10, 20, True))
        await self.comprobar_ping(caja)
        await self.comprobar_ping(tecnico)

    async def test_flujo_negociado_reenvia_sin_cambios(self):
        tecnico, caja, sesion = await self.solicitar()
        await self.aceptar(tecnico, caja, sesion, 1, 1)
        # Un campo futuro debe sobrevivir al reenvío.
        extra = p.codificar((20, 123))
        acuse = p.video_ack(sesion, 1 << 40) + extra
        tecnico.enviar(Tipo.VIDEO_ACK, acuse)
        self.assertEqual(await caja.recibir(), (Tipo.VIDEO_ACK, acuse))
        cursor = p.cursor(sesion, 15, 65535, 23, True) + extra
        caja.enviar(Tipo.CURSOR, cursor)
        self.assertEqual(await tecnico.recibir(), (Tipo.CURSOR, cursor))
        await self.terminar()

    async def test_solo_se_negocian_bits_conocidos(self):
        tecnico, caja, sesion = await self.solicitar(0x80000001)
        await self.aceptar(tecnico, caja, sesion, 0x80000001, 1)
        await self.terminar()

    async def test_un_extremo_viejo_impide_el_flujo_en_ambos_sentidos(self):
        for pedidas, aceptadas in [(1, 0), (0, 1)]:
            with self.subTest(pedidas=pedidas, aceptadas=aceptadas):
                tecnico, caja, sesion = await self.solicitar(pedidas)
                await self.aceptar(tecnico, caja, sesion, aceptadas, 0)
                await self.comprobar_descarte(tecnico, caja, sesion)
                await self.terminar()

    async def test_otra_sesion_no_hereda_el_flujo_de_las_conexiones(self):
        tecnico, caja, primera = await self.solicitar()
        await self.aceptar(tecnico, caja, primera, 1, 1)
        tecnico.enviar(Tipo.CLOSE, p.cierre(primera, p.Cierre.USUARIO))
        self.assertEqual((await caja.recibir())[0], Tipo.CLOSE)
        segunda = await self.pedir(tecnico, 123456789)
        self.assertEqual((await caja.recibir())[0], Tipo.SESSION_REQUEST)
        await self.aceptar(tecnico, caja, segunda, 0, 0)
        await self.comprobar_descarte(tecnico, caja, primera)
        await self.comprobar_descarte(tecnico, caja, segunda)
        await self.terminar()

    async def test_antes_de_aceptar_y_sin_permiso_de_ver_se_ignoran(self):
        tecnico, caja, sesion = await self.solicitar()
        await self.comprobar_descarte(tecnico, caja, sesion)
        await self.aceptar(tecnico, caja, sesion, 1, 1)
        self.relay.sesiones[sesion].concedidos = p.PERM_CONTROL
        await self.comprobar_descarte(tecnico, caja, sesion)
        await self.terminar()

    async def test_sentido_incorrecto_sesion_ajena_o_inexistente_se_ignoran(self):
        tecnico, caja, sesion = await self.solicitar()
        await self.aceptar(tecnico, caja, sesion, 1, 1)
        await self.comprobar_descarte(caja, tecnico, sesion)
        otro, _ = await self.presentar(TOKEN_OTRO)
        otro.enviar(Tipo.VIDEO_ACK, p.video_ack(sesion, 5))
        otro.enviar(Tipo.CURSOR, p.cursor(sesion, 0, 0, 0, False))
        await self.comprobar_ping(otro)
        await self.comprobar_descarte(tecnico, caja, b'x' * 16)
        await self.terminar()

    async def test_limite_por_segundo_independiente_por_tipo_y_conexion(self):
        await self.iniciar()
        acuse = p.trama(Tipo.VIDEO_ACK, p.video_ack(b'x' * 16, 1))
        cursor = p.trama(Tipo.CURSOR, p.cursor(b'x' * 16, 1, 2, 3, True))
        # Sin sesión se ignoran, pero igual cuentan. Solo se fija el reloj del relay.
        with patch('relay.servidor.time') as reloj:
            reloj.monotonic.return_value = 10
            tecnico, _ = await self.presentar(TOKEN_TECNICO)
            caja, _ = await self.presentar(TOKEN_CAJA)
            for cliente in (tecnico, caja):
                cliente.enviar_crudo((acuse + cursor) * 240)
                await self.comprobar_ping(cliente)
            reloj.monotonic.return_value = 11
            for cliente, trama in [(tecnico, acuse), (caja, cursor)]:
                cliente.enviar_crudo(trama * 240)
                await self.comprobar_ping(cliente)
                cliente.enviar_crudo(trama)
                self.assertTrue(await cliente.cortado())
        await self.terminar()

    async def test_cargas_invalidas_o_demasiado_grandes_cortan(self):
        await self.iniciar()
        for tipo, carga in [(Tipo.VIDEO_ACK, p.video_ack(b'x', 1)),
                            (Tipo.CURSOR, p.cursor(b'x' * 16, 16, 0, 0, True))]:
            for datos in [p.trama(tipo, carga), p.cabecera(tipo, MAX_CONTROL + 1)]:
                with self.subTest(tipo=tipo, datos=datos):
                    cliente, _ = await self.presentar(TOKEN_TECNICO)
                    cliente.enviar_crudo(datos)
                    self.assertTrue(await cliente.cortado())
        await self.terminar()

    async def test_cursor_descarta_solo_el_atrasado(self):
        tecnico, caja, sesion = await self.solicitar()
        await self.aceptar(tecnico, caja, sesion, 1, 1)
        with patch.object(self.relay.sesiones[sesion].tecnico, 'pendiente') as pendiente:
            pendiente.return_value = 256 * 1024 + 1
            caja.enviar(Tipo.CURSOR, p.cursor(sesion, 1, 1, 1, True))
            await self.comprobar_ping(caja)
            pendiente.return_value = 256 * 1024
            actual = p.cursor(sesion, 2, 2, 2, False)
            caja.enviar(Tipo.CURSOR, actual)
            self.assertEqual(await tecnico.recibir(), (Tipo.CURSOR, actual))
        await self.terminar()

    async def test_video_sin_flujo_espera_al_proximo_clave_tras_superar_768_kib(self):
        tecnico, caja, sesion = await self.solicitar(0)
        await self.aceptar(tecnico, caja, sesion, 0, 0)
        with patch.object(self.relay.sesiones[sesion].tecnico, 'pendiente') as pendiente:
            pendiente.return_value = 768 * 1024 + 1
            caja.enviar(Tipo.VIDEO, p.video(sesion, 1, 640, 480, False, b'1'))
            await self.comprobar_ping(caja)
            pendiente.return_value = 768 * 1024
            caja.enviar(Tipo.VIDEO, p.video(sesion, 2, 640, 480, False, b'2'))
            for secuencia, clave in [(3, True), (4, False)]:
                video = p.video(sesion, secuencia, 640, 480, clave, b'vp8')
                caja.enviar(Tipo.VIDEO, video)
                self.assertEqual(await tecnico.recibir(), (Tipo.VIDEO, video))
        await self.terminar()
