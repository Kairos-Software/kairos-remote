from relay import protocolo as p
from relay.protocolo import Tipo
from relay.tests.test_servidor import BaseRelay, TOKEN_CAJA, TOKEN_OTRO, TOKEN_TECNICO


class ChatSettingsTests(BaseRelay):
    async def test_settings(self):
        for ask, grant, rights in ((128, 128, 3), (128, 128, 1), (0, 128, 3), (128, 0, 3)):
            await self.iniciar()
            a, _ = await self.presentar(TOKEN_TECNICO)
            b, code = await self.presentar(TOKEN_CAJA)
            sid = await self.pedir(a, code, permisos=3, funciones=ask)
            await b.recibir()
            b.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sid, rights, funciones=grant))
            await a.recibir()
            for source, peer, op, pairs, text in ((a, b, p.GET, b'', ''), (a, b, p.APPLY, b'\x04\x02', ''),
                                                  (b, a, p.VALUES, b'\x04\x01', '0.8.1')):
                data = p.codificar((1, sid), (2, op), (3, pairs), (5, text))
                peer.enviar(Tipo.SETTINGS, data)
                source.enviar(Tipo.SETTINGS, data)
                if rights & 2 and ask & grant:
                    self.assertEqual(await peer.recibir(), (Tipo.SETTINGS, data))
            for client in (a, b):
                client.enviar(Tipo.PING)
                self.assertEqual(await client.recibir(), (Tipo.PING, b''))
            await self.terminar()

    async def test_sensibles_y_registro(self):
        """055, decisión del propietario: inicio, seguridad, privacidad y acceso se cambian desde la sesión.
        El historial guarda qué ajustes se tocaron, nunca los valores ni la contraseña."""
        await self.iniciar()
        a, _ = await self.presentar(TOKEN_TECNICO)
        b, code = await self.presentar(TOKEN_CAJA)
        sid = await self.pedir(a, code, permisos=3, funciones=128)
        await b.recibir()
        b.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sid, 3, funciones=128))
        await a.recibir()
        aplicar = p.codificar((1, sid), (2, p.APPLY), (3, b'\x03\x01\x07\x00\x10\x01'))
        clave = p.codificar((1, sid), (2, p.ACCESS), (5, 'Clave-secreta-55'))
        quitar = p.codificar((1, sid), (2, p.ACCESS))
        for data in (aplicar, clave, quitar):
            b.enviar(Tipo.SETTINGS, data)  # el asistido no puede pedirlo: se descarta
            a.enviar(Tipo.SETTINGS, data)
            self.assertEqual(await b.recibir(), (Tipo.SETTINGS, data))
        for client in (a, b):
            client.enviar(Tipo.PING)
            self.assertEqual(await client.recibir(), (Tipo.PING, b''))
        await self.terminar()
        sesion = await self.sesion_bd(sid)
        ajustes = [c['ajustes'] for c in sesion.ajustes_remotos]
        self.assertEqual(ajustes, [['iniciar con Windows', 'aceptar solicitudes', 'solo actualizar a mano'],
                                   ['contraseña de acceso'], ['contraseña de acceso (quitada)']])
        self.assertNotIn('Clave-secreta', str(sesion.ajustes_remotos))

    def test_validation(self):
        cid = b'a' * 16
        for bad in (b'\0\0', b'\x04\x03', b'\x04', b'\x04\0\x04\1', b'\x02\1', b'\x12\0'):
            with self.assertRaises(p.ErrorProtocolo):
                p.leer_settings(p.codificar((1, cid), (2, p.APPLY), (3, bad)))
        for bad in ((5, 'x' * 129), (5, 'a\nb'), (3, b'\x08\x01'), (4, 'nombre')):
            with self.assertRaises(p.ErrorProtocolo):
                p.leer_settings(p.codificar((1, cid), (2, p.ACCESS), bad))
        for op, text, name in ((p.OPEN, '', ''), (p.MESSAGE, '\0', ''), (p.OPEN, 'x' * 2001, ''),
                               (p.READ, 'x', ''), (p.OPEN, 'x', 'con' + chr(7)), (p.UNAVAILABLE, '', '')):
            with self.assertRaises(p.ErrorProtocolo):
                p.leer_prechat(p.prechat(cid, op, 123456789, text, name))

    async def receive(self, client, delivered=False):
        """Siguiente PRECHAT; el aviso de entrega (056) se saltea salvo que se pida."""
        while True:
            kind, data = await client.recibir()
            self.assertEqual(kind, Tipo.PRECHAT)
            message = p.leer_prechat(data, server=True)
            if delivered or message[1] != p.DELIVERED:
                return message

    async def entrega(self, client):
        kind, data = await client.recibir()
        c = p.campos(data, enteros=(2, 3, 6, 7))
        self.assertEqual((kind, p._entero(c, 2)), (Tipo.PRECHAT, p.DELIVERED))
        return p._entero(c, 7)

    async def test_nombre_y_verificado(self):
        """055: el chat muestra el nombre que eligió el emisor; la marca de verificado la pone el relay solo si
        la app del emisor tiene iniciada la sesión de un usuario activo del panel."""
        import os
        from django.contrib.auth.models import User
        from dispositivos.models import Equipo
        await self.iniciar()
        a, origin = await self.presentar(TOKEN_TECNICO, 3)
        b, code = await self.presentar(TOKEN_CAJA, 3)
        viejo, code_viejo = await self.presentar(TOKEN_OTRO, 1)  # Windows 0.8.1: sin chat previo

        async def entregado(cliente):
            kind, data = await cliente.recibir()
            self.assertEqual(kind, Tipo.PRECHAT)
            c = p.campos(data, enteros=(2, 3, 6))
            return p._texto(c, 5, 128), p._entero(c, 6)

        await Equipo.objects.filter(codigo=code).aupdate(acceso_configurado=True)
        a.enviar(Tipo.PRECHAT, p.prechat(b'v' * 16, p.OPEN, code, 'hola', 'Ana   de Soporte'))
        self.assertEqual(await entregado(b), ('Ana de Soporte', 0))  # sin sesión del panel: sin marca
        self.assertEqual(await self.entrega(a), 0)  # 056: sin verificar, no se revela si tiene contraseña
        with self.assertRaises(p.ErrorProtocolo):  # el cliente no puede ponerse la marca
            p.leer_prechat(p.codificar((1, b'w' * 16), (2, p.OPEN), (3, code), (4, 'x'), (6, 1)))
        usuario = await User.objects.acreate(username='ana-soporte')
        await Equipo.objects.filter(codigo=origin).aupdate(sesion_cuenta=usuario)
        a.cerrar()
        self.assertEqual((await self.receive(b))[1], p.CLOSE_CHAT)
        a, origin = await self.presentar(TOKEN_TECNICO, 3)  # conexión nueva: sin caché de verificación
        a.enviar(Tipo.PRECHAT, p.prechat(b'x' * 16, p.OPEN, code, 'de nuevo'))
        self.assertEqual(await entregado(b), ('SOPORTE-01', 1))  # sin nombre propio: el del equipo
        self.assertEqual(await self.entrega(a), 2)  # 056: verificado y el destino tiene contraseña de acceso
        # Solicitud de sesión: nombre del chat y marca solo para receptores con la capacidad 2.
        sesion = os.urandom(16)
        a.enviar(Tipo.SESSION_REQUEST, p.solicitud(sesion, code, p.PERM_VER, 'x', nombre_chat='Ana · Soporte'))
        kind, data = await b.recibir()
        c = p.campos(data, enteros=(6, 8))
        self.assertEqual((p._texto(c, 7, 256), p._entero(c, 8)), ('Ana · Soporte', 1))
        a.enviar(Tipo.SESSION_REQUEST, p.solicitud(os.urandom(16), code_viejo, p.PERM_VER, 'x', nombre_chat='Ana'))
        kind, data = await viejo.recibir()
        self.assertEqual(kind, Tipo.SESSION_REQUEST)
        self.assertNotIn(7, p.campos(data, enteros=(6, 8)))
        self.assertNotIn(8, p.campos(data, enteros=(6, 8)))
        await self.terminar()

    async def test_membership_and_disconnect(self):
        await self.iniciar()
        a, origin = await self.presentar(TOKEN_TECNICO, 3)
        b, code = await self.presentar(TOKEN_CAJA, 2)
        c, _ = await self.presentar(TOKEN_OTRO, 2)
        cid = b'a' * 16
        b.enviar(Tipo.PRECHAT, p.prechat(cid, p.MESSAGE, origin, 'fuera'))
        self.assertEqual((await self.receive(b))[1], p.UNAVAILABLE)
        a.enviar(Tipo.PRECHAT, p.prechat(cid, p.OPEN, code, '😀' * 2000))
        self.assertEqual(await self.receive(b), (cid, p.OPEN, origin, '😀' * 2000, 'SOPORTE-01'))
        c.enviar(Tipo.PRECHAT, p.prechat(cid, p.MESSAGE, origin, 'ajeno'))
        self.assertEqual((await self.receive(c))[1], p.UNAVAILABLE)
        for op, text in ((p.READ, ''), (p.MESSAGE, 'listo')):
            b.enviar(Tipo.PRECHAT, p.prechat(cid, op, origin, text))
            self.assertEqual((await self.receive(a))[:4], (cid, op, code, text))
        a.cerrar()
        self.assertEqual((await self.receive(b))[1], p.CLOSE_CHAT)
        self.assertFalse(self.relay.chats)
        await self.terminar()

    async def test_legacy_and_limits(self):
        await self.iniciar()
        a, _ = await self.presentar(TOKEN_TECNICO, 3)
        b, code = await self.presentar(TOKEN_CAJA, 1)
        for i in range(6):
            a.enviar(Tipo.PRECHAT, p.prechat(bytes([i+1])*16, p.OPEN, code if i % 2 else 123123123, 'hola'))
            self.assertEqual((await self.receive(a))[1], p.UNAVAILABLE if i < 5 else p.THROTTLED)
        b.enviar(Tipo.PING)
        self.assertEqual(await b.recibir(), (Tipo.PING, b''))
        await self.terminar()

    async def test_message_limit_close(self):
        await self.iniciar()
        a, _ = await self.presentar(TOKEN_TECNICO, 2)
        b, code = await self.presentar(TOKEN_CAJA, 2)
        cid = b'b' * 16
        for i in range(31):
            a.enviar(Tipo.PRECHAT, p.prechat(cid, p.MESSAGE if i else p.OPEN, code, 'hola'))
            if i < 30:
                await self.receive(b)
        self.assertEqual((await self.receive(a))[1], p.THROTTLED)
        a.enviar(Tipo.PRECHAT, p.prechat(cid, p.CLOSE_CHAT, code))
        self.assertEqual((await self.receive(b))[1], p.CLOSE_CHAT)
        self.assertFalse(self.relay.chats)
        await self.terminar()

    async def test_size_and_rate(self):
        await self.iniciar()
        for kind, limit in ((Tipo.SETTINGS, p.MAX_SETTINGS), (Tipo.PRECHAT, p.MAX_PRECHAT)):
            c, _ = await self.presentar(TOKEN_TECNICO, 3)
            c.enviar_crudo(p.cabecera(kind, limit+1))
            self.assertTrue(await c.cortado())
        c, _ = await self.presentar(TOKEN_TECNICO)
        for _ in range(11):
            c.enviar(Tipo.SETTINGS, p.codificar((1, b's'*16), (2, p.GET)))
        self.assertTrue(await c.cortado())
        await self.terminar()

    async def test_expiry_and_hour(self):
        import collections
        import time
        await self.iniciar()
        a, origin = await self.presentar(TOKEN_TECNICO, 3)
        b, code = await self.presentar(TOKEN_CAJA, 2)
        cid = b'e' * 16
        a.enviar(Tipo.PRECHAT, p.prechat(cid, p.OPEN, code, 'hola'))
        self.assertEqual((await self.receive(b))[1], p.OPEN)
        # La devolución de llamada programada a las 24 h vence para los dos.
        self.relay._close_chat(cid)
        for client in (a, b):
            self.assertEqual((await self.receive(client))[1], p.CLOSE_CHAT)
        b.enviar(Tipo.PRECHAT, p.prechat(cid, p.MESSAGE, origin, 'tarde'))
        self.assertEqual((await self.receive(b))[1], p.UNAVAILABLE)
        self.relay.openings[origin] = collections.deque([time.monotonic()-90]*30)
        a.enviar(Tipo.PRECHAT, p.prechat(cid, p.OPEN, code, 'otro'))
        self.assertEqual((await self.receive(a))[1], p.THROTTLED)
        await self.terminar()
