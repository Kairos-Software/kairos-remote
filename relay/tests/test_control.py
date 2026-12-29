"""Control con mouse y teclado, portapapeles y acceso con contraseña a través del relay (entrada 037)."""
import asyncio

from relay import protocolo as p
from relay.protocolo import ErrorProtocolo, Evento, Rechazo, Tipo
from relay.tests.test_servidor import TOKEN_CAJA, TOKEN_TECNICO, RelayTests

from django.test import SimpleTestCase, TestCase

TODOS = p.PERM_VER | p.PERM_CONTROL | p.PERM_PORTAPAPELES
SESION = bytes(range(1, 17))


class MensajesTests(SimpleTestCase):
    def test_vectores_de_la_prueba_de_acceso(self):
        # Los mismos de motor/PROTOCOLO.md: el motor C++ y la app Android deben dar lo mismo.
        self.assertEqual(p.prueba_acceso('Clave-Prueba-2026', 960833734).hex(),
                         'c2b0980d4e38dfe89f87cf6f7ea539e3e323e5ddca0c7a31b90ae2ff70621811')
        self.assertEqual(p.prueba_acceso('ñandú 123', 123456789).hex(),
                         '6a2038f2a0294e35e3cd12e27857d6305247396cc3b085f59da8bfcb43f4e341')

    def test_solicitud_con_prueba(self):
        prueba = p.prueba_acceso('Clave-Prueba-2026', 960833734)
        carga = p.solicitud(SESION, 960833734, TODOS, '', prueba)
        self.assertEqual(carga.hex(), '0a100102030405060708090a0b0c0d0e0f1010c6d194ca0318072a20' + prueba.hex())
        self.assertEqual(p.leer_solicitud(carga), (SESION, 960833734, TODOS, '', prueba))
        with self.assertRaises(ErrorProtocolo):
            p.leer_solicitud(p.solicitud(SESION, 960833734, TODOS, '', b'\x01' * 31))

    def test_input_valido(self):
        casos = [
            (Evento.MOVER, dict(x=65535, y=0)),
            (Evento.BAJAR, dict(x=10, y=20, boton=1)),
            (Evento.SUBIR, dict(boton=3)),
            (Evento.RUEDA, dict(rueda=-120)),
            (Evento.RUEDA, dict(rueda=1200)),
            (Evento.TECLA_ABAJO, dict(tecla=0x0D)),
            (Evento.TECLA_ARRIBA, dict(tecla=254)),
            (Evento.TEXTO, dict(texto='ñ' * 32)),
        ]
        for tipo, campos in casos:
            with self.subTest(tipo=tipo, campos=campos):
                self.assertEqual(p.leer_input(p.input_evento(SESION, tipo, **campos)), (SESION, tipo))

    def test_input_invalido(self):
        casos = [
            p.input_evento(SESION, 0),
            p.input_evento(SESION, 8),
            p.input_evento(SESION, Evento.MOVER, x=65536),
            p.input_evento(SESION, Evento.BAJAR, boton=0),
            p.input_evento(SESION, Evento.SUBIR, boton=4),
            p.input_evento(SESION, Evento.RUEDA, rueda=0),
            p.input_evento(SESION, Evento.RUEDA, rueda=-1201),
            p.input_evento(SESION, Evento.TECLA_ABAJO, tecla=0),
            p.input_evento(SESION, Evento.TECLA_ARRIBA, tecla=255),
            p.input_evento(SESION, Evento.TEXTO),
            p.input_evento(SESION, Evento.TEXTO, texto='a' * 65),
            p.input_evento(b'\x00' * 16, Evento.MOVER),
            bytes.fromhex('0a10') + SESION + bytes.fromhex('1007420 2c328'.replace(' ', '')),  # UTF-8 inválido
        ]
        for carga in casos:
            with self.subTest(carga=carga.hex()), self.assertRaises(ErrorProtocolo):
                p.leer_input(carga)

    def test_portapapeles(self):
        texto = 'línea 1\r\nlínea 2'
        self.assertEqual(p.leer_portapapeles(p.portapapeles(SESION, texto)), (SESION, texto))
        self.assertEqual(p.leer_portapapeles(p.portapapeles(SESION, '')), (SESION, ''))
        with self.assertRaises(ErrorProtocolo):
            p.leer_portapapeles(p.portapapeles(SESION, 'a' * (p.MAX_PORTAPAPELES + 1)))


class ControlRelayTests(TestCase):
    """Usa los mismos equipos y ayudantes que las pruebas del relay, sin repetir sus casos."""
    setUpTestData = RelayTests.__dict__['setUpTestData']
    iniciar = RelayTests.iniciar
    terminar = RelayTests.terminar
    presentar = RelayTests.presentar
    pedir = RelayTests.pedir
    sesion_bd = RelayTests.sesion_bd

    async def sesion_activa(self, concedidos, plataforma=0):
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        caja, _ = await self.presentar(TOKEN_CAJA)
        sesion = await self.pedir(tecnico, 123456789, permisos=TODOS)
        await caja.recibir()
        caja.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sesion, concedidos, plataforma))
        tipo, carga = await tecnico.recibir()
        self.assertEqual((tipo, p.leer_aceptacion(carga)[1:]), (Tipo.SESSION_ACCEPT, (concedidos, plataforma)))
        return tecnico, caja, sesion

    async def test_plataforma_android_llega_al_tecnico(self):
        # Entrada 038: el teléfono asistido avisa que es Android; el relay lo reenvía con los permisos recortados.
        await self.iniciar()
        tecnico, caja, sesion = await self.sesion_activa(TODOS, p.Plataforma.ANDROID)
        video = p.video(sesion, 1, 720, 1600, True, b'vp8')
        caja.enviar(Tipo.VIDEO, video)
        self.assertEqual(await tecnico.recibir(), (Tipo.VIDEO, video))
        await self.terminar()

    async def test_input_y_portapapeles_con_permisos(self):
        await self.iniciar()
        tecnico, caja, sesion = await self.sesion_activa(TODOS)
        evento = p.input_evento(sesion, Evento.BAJAR, x=100, y=200, boton=1)
        tecnico.enviar(Tipo.INPUT, evento)
        self.assertEqual(await caja.recibir(), (Tipo.INPUT, evento))
        texto = p.portapapeles(sesion, 'copiado en el técnico')
        tecnico.enviar(Tipo.CLIPBOARD, texto)
        self.assertEqual(await caja.recibir(), (Tipo.CLIPBOARD, texto))
        grande = p.portapapeles(sesion, 'x' * p.MAX_PORTAPAPELES)
        caja.enviar(Tipo.CLIPBOARD, grande)
        self.assertEqual(await tecnico.recibir(), (Tipo.CLIPBOARD, grande))
        # El equipo asistido no puede mandar INPUT al técnico.
        caja.enviar(Tipo.INPUT, p.input_evento(sesion, Evento.MOVER))
        self.assertTrue(await tecnico.nada())
        await self.terminar()

    async def test_solo_ver_no_reenvia_control_ni_portapapeles(self):
        await self.iniciar()
        tecnico, caja, sesion = await self.sesion_activa(p.PERM_VER)
        tecnico.enviar(Tipo.INPUT, p.input_evento(sesion, Evento.TECLA_ABAJO, tecla=0x41))
        tecnico.enviar(Tipo.CLIPBOARD, p.portapapeles(sesion, 'secreto'))
        self.assertTrue(await caja.nada())
        caja.enviar(Tipo.CLIPBOARD, p.portapapeles(sesion, 'secreto'))
        self.assertTrue(await tecnico.nada())
        await self.terminar()

    async def test_input_antes_de_aceptar_se_descarta(self):
        await self.iniciar()
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        caja, _ = await self.presentar(TOKEN_CAJA)
        sesion = await self.pedir(tecnico, 123456789, permisos=TODOS)
        await caja.recibir()
        tecnico.enviar(Tipo.INPUT, p.input_evento(sesion, Evento.MOVER, x=1, y=1))
        self.assertTrue(await caja.nada())
        await self.terminar()

    async def test_input_invalido_o_en_exceso_corta_al_tecnico(self):
        await self.iniciar()
        tecnico, caja, sesion = await self.sesion_activa(TODOS)
        tecnico.enviar(Tipo.INPUT, p.input_evento(sesion, Evento.BAJAR, boton=9))
        self.assertTrue(await tecnico.cortado())
        await self.terminar()

        await self.iniciar()
        tecnico, caja, sesion = await self.sesion_activa(TODOS)
        evento = p.trama(Tipo.INPUT, p.input_evento(sesion, Evento.MOVER, x=5, y=5))
        tecnico.enviar_crudo(evento * 450)
        self.assertTrue(await tecnico.cortado())
        await self.terminar()

    async def test_portapapeles_demasiado_grande_corta(self):
        await self.iniciar()
        tecnico, caja, sesion = await self.sesion_activa(TODOS)
        tecnico.enviar_crudo(p.cabecera(Tipo.CLIPBOARD, 300000))
        self.assertTrue(await tecnico.cortado())
        await self.terminar()

    async def test_prueba_de_acceso_llega_al_receptor_y_su_rechazo_al_tecnico(self):
        await self.iniciar()
        tecnico, _ = await self.presentar(TOKEN_TECNICO)
        caja, _ = await self.presentar(TOKEN_CAJA)
        prueba = p.prueba_acceso('Clave-Prueba-2026', 123456789)
        sesion = b'\x07' * 16
        tecnico.enviar(Tipo.SESSION_REQUEST, p.solicitud(sesion, 123456789, TODOS, 'falso', prueba))
        tipo, carga = await caja.recibir()
        _, _, _, nombre, recibida = p.leer_solicitud(carga)
        self.assertEqual(recibida, prueba)
        self.assertIn('111 222 333', nombre)
        caja.enviar(Tipo.SESSION_REJECT, p.rechazo(sesion, Rechazo.CLAVE_INCORRECTA))
        tipo, carga = await tecnico.recibir()
        self.assertEqual(p.leer_rechazo(carga), (sesion, Rechazo.CLAVE_INCORRECTA))
        await asyncio.sleep(0.05)
        s = await self.sesion_bd(sesion)
        self.assertEqual(s.estado, 'rechazada')
        await self.terminar()
