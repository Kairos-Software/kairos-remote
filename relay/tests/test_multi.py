"""Varias sesiones simultáneas en la misma conexión TCP."""
from unittest.mock import patch

from dispositivos.models import Equipo
from dispositivos.servicios import hash_token
from relay import protocolo as p
from relay.protocolo import Cierre, Rechazo, Tipo
from .test_servidor import BaseRelay, TOKEN_TECNICO, TOKEN_CAJA, TOKEN_OTRO


class MultiTests(BaseRelay):
    async def abrir(self, a=1, b=1):
        await self.iniciar()
        self.a, _ = await self.presentar(TOKEN_TECNICO, a)
        self.b, self.bid = await self.presentar(TOKEN_CAJA, b)
        self.c, self.cid = await self.presentar(TOKEN_OTRO, 1)

    async def conectar(self, origen, destino, codigo, funciones=0):
        sid = await self.pedir(origen, codigo, 3, funciones=funciones)
        tipo, datos = await destino.recibir()
        self.assertEqual((tipo, p.leer_solicitud(datos)[0]), (Tipo.SESSION_REQUEST, sid))
        destino.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sid, 3, funciones=funciones))
        tipo, datos = await origen.recibir()
        self.assertEqual((tipo, p.leer_aceptacion(datos)[:2]), (Tipo.SESSION_ACCEPT, (sid, 3)))
        if destino is self.b:
            esperado = b'Caja principal' if self.relay.sesiones[sid].tecnico.multi else b''
            self.assertEqual(p.campos(datos).get(5, (2, b''))[1], esperado)
        return sid

    async def ocupado(self, origen, codigo):
        sid = await self.pedir(origen, codigo)
        self.assertEqual(await origen.recibir(), (Tipo.SESSION_REJECT, p.rechazo(sid, Rechazo.OCUPADO)))
        return sid

    async def test_dos_tecnicos_video_aislado_y_cierre_individual(self):
        await self.abrir()
        try:
            ab = await self.conectar(self.a, self.b, self.bid)
            cb = await self.conectar(self.c, self.b, self.bid)
            for sid, tecnico in [(ab, self.a), (cb, self.c)]:
                video = p.video(sid, 0, 640, 480, True, b'vp8')
                self.b.enviar(Tipo.VIDEO, video)
                self.assertEqual(await tecnico.recibir(), (Tipo.VIDEO, video))
            self.a.enviar(Tipo.CLOSE, p.cierre(ab, Cierre.USUARIO))
            self.assertEqual(await self.b.recibir(), (Tipo.CLOSE, p.cierre(ab, Cierre.USUARIO)))
            evento = p.input_evento(cb, p.Evento.MOVER)
            self.c.enviar(Tipo.INPUT, evento)
            self.assertEqual(await self.b.recibir(), (Tipo.INPUT, evento))
            self.assertEqual(set(self.relay.sesiones), {cb})
            self.assertTrue(await self.c.nada(0.05))
        finally:
            await self.terminar()

    async def test_dos_destinos_input_independiente(self):
        await self.abrir()
        try:
            ab = await self.conectar(self.a, self.b, self.bid)
            ac = await self.conectar(self.a, self.c, self.cid)
            with patch('relay.servidor.MAX_INPUT_POR_SEGUNDO', 2):
                for sid, receptor in [(ab, self.b), (ac, self.c)]:
                    evento = p.input_evento(sid, p.Evento.MOVER)
                    for _ in range(2):
                        self.a.enviar(Tipo.INPUT, evento)
                        self.assertEqual(await receptor.recibir(), (Tipo.INPUT, evento))
                self.assertTrue(await self.b.nada(0.05))
                self.a.enviar(Tipo.INPUT, evento)
                self.assertTrue(await self.a.cortado())
        finally:
            await self.terminar()

    async def test_cadena_desconexion_y_reemplazo(self):
        await self.abrir()
        try:
            ab = await self.conectar(self.a, self.b, self.bid)
            bc = await self.conectar(self.b, self.c, self.cid)
            await self.presentar(TOKEN_CAJA, 1)
            self.assertTrue(await self.b.cortado())
            for sid, otro in [(ab, self.a), (bc, self.c)]:
                self.assertEqual(await otro.recibir(), (Tipo.CLOSE, p.cierre(sid, Cierre.ERROR)))
                self.assertEqual((await self.sesion_bd(sid)).estado, 'cortada')
            self.assertFalse(self.relay.sesiones)
        finally:
            await self.terminar()

    async def test_receptor_viejo(self):
        await self.abrir(b=0)
        try:
            await self.conectar(self.a, self.b, self.bid)
            sid = await self.ocupado(self.c, self.bid)
            self.assertEqual((await self.sesion_bd(sid)).estado, 'ocupado')
        finally:
            await self.terminar()

    async def test_tecnico_viejo(self):
        await self.abrir(a=0)
        try:
            await self.conectar(self.a, self.b, self.bid)
            sid = await self.ocupado(self.a, self.cid)
            self.assertEqual((await self.sesion_bd(sid)).estado, 'ocupado')
        finally:
            await self.terminar()

    async def test_duplicado_pendiente(self):
        await self.abrir()
        try:
            await self.pedir(self.a, self.bid)
            await self.b.recibir()
            await self.ocupado(self.a, self.bid)
            self.assertEqual(len(self.relay.sesiones), 1)
        finally:
            await self.terminar()

    async def test_duplicado_activo_y_nuevo_pedido_tras_cierre(self):
        await self.abrir()
        try:
            ab = await self.conectar(self.a, self.b, self.bid)
            repetida = await self.ocupado(self.a, self.bid)
            self.assertEqual((await self.sesion_bd(repetida)).estado, 'ocupado')
            self.a.enviar(Tipo.CLOSE, p.cierre(ab, Cierre.USUARIO))
            self.assertEqual(await self.b.recibir(), (Tipo.CLOSE, p.cierre(ab, Cierre.USUARIO)))
            self.assertNotEqual(await self.conectar(self.a, self.b, self.bid), ab)
        finally:
            await self.terminar()

    async def test_flujo_y_escritorio_se_cuentan_por_sesion(self):
        await self.abrir()
        try:
            funciones = p.FUNCION_FLUJO | p.FUNCION_PRIVACIDAD
            ab = await self.conectar(self.a, self.b, self.bid, funciones)
            ac = await self.conectar(self.a, self.c, self.cid, funciones)
            with patch('relay.servidor.MAX_FLUJO_POR_SEGUNDO', 2):
                for sid, receptor in [(ab, self.b), (ac, self.c)]:
                    for n in (1, 2):
                        ack = p.video_ack(sid, n)
                        self.a.enviar(Tipo.VIDEO_ACK, ack)
                        self.assertEqual(await receptor.recibir(), (Tipo.VIDEO_ACK, ack))
                    mantener = p.codificar((1, sid), (2, 5))
                    for _ in range(20):
                        self.a.enviar(Tipo.PRIVACY, mantener)
                        self.assertEqual(await receptor.recibir(), (Tipo.PRIVACY, mantener))
        finally:
            await self.terminar()

    async def test_tope_16(self):
        await self.abrir()
        try:
            await self.conectar(self.a, self.b, self.bid)
            for index in range(15):
                token = bytes([20 + index]) * 32
                await Equipo.objects.acreate(token_hash=hash_token(token), codigo=600000000 + index)
                otro, _ = await self.presentar(token, 1)
                await self.conectar(otro, self.b, self.bid)
            await self.ocupado(self.c, self.bid)
            self.assertEqual(len(self.relay.sesiones), 16)
        finally:
            await self.terminar()

    async def test_desconexion_directa_con_pedido_y_sesion_activa(self):
        await self.abrir()
        try:
            ab = await self.conectar(self.a, self.b, self.bid)
            cb = await self.pedir(self.c, self.bid)
            self.assertEqual((await self.b.recibir())[0], Tipo.SESSION_REQUEST)
            self.b.cerrar()
            self.assertEqual(await self.a.recibir(), (Tipo.CLOSE, p.cierre(ab, Cierre.ERROR)))
            self.assertEqual(await self.c.recibir(), (Tipo.SESSION_REJECT, p.rechazo(cb, Rechazo.NO_CONECTADO)))
            self.assertFalse(self.relay.sesiones)
        finally:
            await self.terminar()

    async def test_techo_global_y_tramas_ajenas(self):
        await self.abrir()
        try:
            # Los identificadores inventados también consumen el techo de la conexión.
            with patch('relay.servidor.MAX_INPUT_POR_SEGUNDO', 2):
                for i in range(8):
                    self.a.enviar(Tipo.INPUT, p.input_evento(bytes([i + 1]) * 16, p.Evento.MOVER))
                self.a.enviar(Tipo.PING)
                self.assertEqual(await self.a.recibir(), (Tipo.PING, b''))
                self.a.enviar(Tipo.INPUT, p.input_evento(b'x' * 16, p.Evento.MOVER))
                self.assertTrue(await self.a.cortado())
        finally:
            await self.terminar()
