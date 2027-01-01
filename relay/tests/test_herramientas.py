import asyncio
import struct
from unittest.mock import patch

from relay import protocolo as p
from relay.protocolo import Tipo
from relay.servidor import LIMITE_COLA_VIDEO, MAX_ESPECIAL
from relay.tests.test_servidor import BaseRelay, TOKEN_CAJA, TOKEN_TECNICO


class ToolsTests(BaseRelay):
    async def connect(self, request=7, grant=7, perms=15):
        await self.iniciar()
        a, _ = await self.presentar(TOKEN_TECNICO)
        b, code = await self.presentar(TOKEN_CAJA)
        sid = await self.pedir(a, code, permisos=15, funciones=request)
        self.assertEqual(p.leer_solicitud((await b.recibir())[1])[-1], request)
        b.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sid, perms, funciones=grant))
        _, rights, _, features = p.leer_aceptacion((await a.recibir())[1])
        self.assertEqual(features, request & grant)
        self.assertEqual(rights, perms if features & 2 else perms & ~8)
        return a, b, sid

    async def test_bidirectional(self):
        a, b, sid = await self.connect()
        for source, dest in ((a, b), (b, a)):
            for kind, data in [(Tipo.CHAT, p.codificar((1, sid), (2, ('😀' * 2000).encode()))),
                               (Tipo.FILE, p.codificar((1, sid), (2, 1), (3, 3), (5, bytes(p.MAX_BLOQUE))))]:
                source.enviar(kind, data)
                self.assertEqual(await dest.recibir(), (kind, data))
        await self.terminar()

    async def test_permission_and_legacy(self):
        for request, grant, perms in ((1, 7, 15), (7, 1, 15), (7, 7, 7)):
            a, b, sid = await self.connect(request, grant, perms)
            for source, dest in ((a, b), (b, a)):
                source.enviar(Tipo.FILE, p.codificar((1, sid), (2, 1), (3, 7)))
                source.enviar(Tipo.CHAT, p.codificar((1, b'x' * 16), (2, b'otra')))
                if request & grant == 1:
                    source.enviar(Tipo.CHAT, p.codificar((1, sid), (2, b'vieja')))
                for peer in (source, dest):
                    peer.enviar(Tipo.PING)
                    self.assertEqual(await peer.recibir(), (Tipo.PING, b''))
            await self.terminar()

    async def test_file_manager(self):
        path = b'C:\\datos'
        for request, grant, perms in ((66, 66, 15), (2, 66, 15), (66, 2, 15), (64, 64, 15), (66, 66, 7)):
            a, b, sid = await self.connect(request, grant, perms)
            for op, value, content, route, job in [
                    (1, 0, b'a', path, 1), (2, 42, b'b', path, 1),
                    (8, 0, b'', path, 0), (9, 0, b'\1', b'', 0), (10, 1, b'', b'', 0),
                    (11, 0, b'', path, 0), (12, 0, b'x', path, 0), (13, 0, b'x', path, 0),
                    (14, 0, b'', path, 0), (15, 0, b'error', b'', 0), (16, 0, b'x', b'', 0),
                    (17, 3, b'', b'', 0), (20, 0, b'', b'', 0), (6, 2, b'', b'', 1)]:
                data = p.codificar((1, sid), (2, 1), (3, op), (4, value), (5, content), (7, route), (8, job))
                src, dst = (b, a) if op in (6, 9, 15, 16) else (a, b)
                dst.enviar(Tipo.FILE, data)
                src.enviar(Tipo.FILE, data)
                if request & grant == 66 and perms & 8:
                    self.assertEqual(await dst.recibir(), (Tipo.FILE, data))
                for peer in (src, dst):
                    peer.enviar(Tipo.PING)
                    self.assertEqual(await peer.recibir(), (Tipo.PING, b''))
            await self.terminar()

    def test_manager_bounds(self):
        for op, offset, data, path in [(8, 0, b'', bytes(1037)), (9, 0, bytes(32769), b''),
                                       (10, 20000, b'', b''), (12, 0, bytes(1021), b'C:\\'),
                                       (17, 4, b'', b''), (11, 0, b'', b''), (25, 0, b'', b'')]:
            with self.assertRaises(p.ErrorProtocolo):
                p.leer_archivo(p.codificar((1, b'x' * 16), (2, 1), (3, op), (4, offset), (5, data), (7, path)))

    async def test_clipfiles(self):
        path = b'C:\\temp'
        for request, grant, perms in ((322, 322, 15), (66, 322, 15), (322, 66, 15),
                                      (258, 322, 15), (320, 322, 15), (322, 322, 7)):
            a, b, sid = await self.connect(request, grant, perms)
            for op, offset, data, route in [(21, 0, b'', b''), (22, 0, b'', path),
                                             (23, 0, b'a\0b', path), (24, 1, path + b'\0D:\\foto', b'')]:
                message = p.codificar((1, sid), (2, 1), (3, op), (4, offset), (5, data), (7, route))
                src, dst = (a, b) if op in (21, 23) else (b, a)
                dst.enviar(Tipo.FILE, message)
                src.enviar(Tipo.FILE, message)
                if request & grant == 322 and perms & 8:
                    self.assertEqual(await dst.recibir(), (Tipo.FILE, message))
                for peer in (src, dst):
                    peer.enviar(Tipo.PING)
                    self.assertEqual(await peer.recibir(), (Tipo.PING, b''))
            await self.terminar()

    def test_clip_bounds(self):
        path = b'C:\\temp'
        for op, offset, data, route in [(21, 0, b'a', b''), (22, 0, b'', b'C:\\..\\a'),
                                        (23, 0, b'a\0', path), (23, 0, b'NUL', path),
                                        (23, 0, b'a\0' * 510 + b'b', path), (24, 2, path, b''),
                                        (24, 0, b'C:\\x:s', b''), (24, 0, b'C:\\\xff', b'')]:
            with self.assertRaises(p.ErrorProtocolo):
                p.leer_archivo(p.codificar((1, b'x' * 16), (2, 1), (3, op), (4, offset), (5, data), (7, route)))

    async def test_backpressure(self):
        a, b, sid = await self.connect()
        dest = self.relay.sesiones[sid].receptor
        data = p.codificar((1, sid), (2, 1), (3, 7))
        ready = asyncio.Event()
        with patch.object(dest, 'pendiente', return_value=LIMITE_COLA_VIDEO) as pending, \
                patch.object(dest.writer, 'drain', side_effect=ready.wait) as drain:
            a.enviar(Tipo.FILE, data)
            a.enviar(Tipo.PING)
            self.assertEqual(await a.recibir(), (Tipo.PING, b''))
            self.assertTrue(await b.nada(0.05))
            pending.return_value = 0
            ready.set()
            self.assertEqual(await b.recibir(), (Tipo.FILE, data))
            drain.assert_awaited_once()
        await self.terminar()

    async def test_limits(self):
        await self.iniciar()
        for kind in (Tipo.CHAT, Tipo.FILE):
            a, _ = await self.presentar(TOKEN_TECNICO)
            a.enviar_crudo(p.cabecera(kind, MAX_ESPECIAL[kind] + 1))
            self.assertTrue(await a.cortado())
        for text in (b'', b'\xff', b'\0', b'a' * 2001):
            with self.assertRaises(p.ErrorProtocolo):
                p.leer_chat(p.codificar((1, b'x' * 16), (2, text)))
        await self.terminar()

    async def test_escritorio(self):
        for request, grant, perms in ((63, 63, 15), (63, 63, 1), (7, 63, 15), (63, 1, 15), (8, 8, 3)):
            a, b, sid = await self.connect(request, grant, perms)
            rects = struct.pack('>8h', 0, 0, 1920, 1080, -1280, -80, 0, 944)
            for kind, ops in ((Tipo.MONITORS, (1, 2)), (Tipo.PRIVACY, range(3, 10)), (Tipo.SYSTEM, range(10, 15))):
                for op in ops:
                    extra = [(3, 2), (4, 1), (5, rects if op == 1 else b'')] if op <= 2 else []
                    data = p.codificar((1, sid), (2, op), *extra)
                    src, dst = (a, b) if op in (2, 3, 4, 5, 10, 11) else (b, a)
                    dst.enviar(kind, data)  # dirección equivocada
                    src.enviar(kind, data)
                    if request & grant & p.ESCRITORIO[kind] and (op <= 2 or perms & 2):
                        self.assertEqual(await dst.recibir(), (kind, data))
            for index, rev in [(3, 1), (1, 2)]:
                a.enviar(Tipo.MONITORS, p.codificar((1, sid), (2, 2), (3, index), (4, rev)))
            a.enviar(Tipo.SYSTEM, p.codificar((1, b'x' * 16), (2, 10)))
            for peer in (a, b, a):
                peer.enviar(Tipo.PING)
                self.assertEqual(await peer.recibir(), (Tipo.PING, b''))
            await self.terminar()

    async def test_escritorio_invalido(self):
        await self.iniciar()
        for kind in p.ESCRITORIO:
            a, _ = await self.presentar(TOKEN_TECNICO)
            a.enviar_crudo(p.cabecera(kind, MAX_ESPECIAL[kind] + 1))
            self.assertTrue(await a.cortado())
        for op, index, rects in [(1, 0, b''), (1, 1, bytes(8)), (1, 1, bytes(7)), (2, 17, b''), (2, 0, bytes(8))]:
            with self.assertRaises(p.ErrorProtocolo):
                p.leer_escritorio(Tipo.MONITORS, p.codificar((1, b'x' * 16), (2, op), (3, index), (4, 1), (5, rects)))
        for kind, op in [(Tipo.PRIVACY, 10), (Tipo.SYSTEM, 9), (Tipo.SYSTEM, 15)]:
            with self.assertRaises(p.ErrorProtocolo):
                p.leer_escritorio(kind, p.codificar((1, b'x' * 16), (2, op)))
        await self.terminar()
