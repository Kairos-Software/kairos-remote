"""Tramas y mensajes del relay: ida y vuelta, compatibilidad con el motor C++ y entradas hostiles."""
from django.test import SimpleTestCase

from relay import protocolo as p
from relay.protocolo import ErrorProtocolo, Rechazo, Tipo

SESION = bytes(range(1, 17))


class TramasTests(SimpleTestCase):
    def test_cabecera_ida_y_vuelta(self):
        for tipo in Tipo:
            self.assertEqual(p.leer_cabecera(p.cabecera(tipo, 1234)), (tipo, 1234))
        self.assertEqual(p.trama(Tipo.PING), b'KR\x01\x08\x00\x00\x00\x00')
        self.assertEqual(p.trama(Tipo.VIDEO_ACK), b'KR\x01\x0b\x00\x00\x00\x00')
        self.assertEqual(p.trama(Tipo.CURSOR), b'KR\x01\x0c\x00\x00\x00\x00')

    def test_cabeceras_invalidas(self):
        for mala in [b'XR\x01\x01\x00\x00\x00\x00', b'KR\x02\x01\x00\x00\x00\x00', b'KR\x01\x00\x00\x00\x00\x00',
                     b'KR\x01\x14\x00\x00\x00\x00', b'KR\x01\x05\x00\x40\x00\x01', b'KR\x01']:
            with self.subTest(mala=mala), self.assertRaises(ErrorProtocolo):
                p.leer_cabecera(mala)
        with self.assertRaises(ValueError):
            p.cabecera(20, 0)
        with self.assertRaises(ValueError):
            p.cabecera(Tipo.VIDEO, p.MAX_CARGA + 1)


class MensajesTests(SimpleTestCase):
    def test_solicitud_armada_como_en_el_motor(self):
        # Mismos bytes que motor/tests/test_messages.cpp (test_session_request).
        wire = bytes([0x0A, 16]) + SESION + bytes([0x10, 0x95, 0x9A, 0xEF, 0x3A, 0x18, 0x01])
        self.assertEqual(p.leer_solicitud(wire), (SESION, 123456789, p.PERM_VER, '', b'', 0))
        self.assertEqual(p.solicitud(SESION, 123456789, p.PERM_VER, ''), wire)

    def test_solicitudes_invalidas(self):
        base = bytes([0x0A, 16]) + SESION
        casos = {
            'sin sesión': bytes([0x10, 0x95, 0x9A, 0xEF, 0x3A, 0x18, 0x01]),
            'sesión de 15 bytes': bytes([0x0A, 15]) + SESION[:15] + bytes([0x10, 0x95, 0x9A, 0xEF, 0x3A, 0x18, 1]),
            'sesión en cero': bytes([0x0A, 16]) + bytes(16) + bytes([0x10, 0x95, 0x9A, 0xEF, 0x3A, 0x18, 1]),
            'ID de 8 cifras': base + bytes([0x10, 0x01, 0x18, 0x01]),
            'sin permisos': base + bytes([0x10, 0x95, 0x9A, 0xEF, 0x3A]),
            'permiso desconocido': base + bytes([0x10, 0x95, 0x9A, 0xEF, 0x3A, 0x18, 0x40]),
            'nombre largo': base + bytes([0x10, 0x95, 0x9A, 0xEF, 0x3A, 0x18, 1, 0x22, 100]) + b'a' * 100,
            'nombre con UTF-8 inválido': base + bytes([0x10, 0x95, 0x9A, 0xEF, 0x3A, 0x18, 1, 0x22, 1, 0xFF]),
            'truncado': base[:-3],
            'varint sin fin': base + bytes([0x10]) + b'\xff' * 11,
            'grupo': base + bytes([0x1B]),
            'campo cero': bytes([0x02, 0x00]) + base,
            'entero como bytes': base + bytes([0x12, 0x01, 0x00, 0x18, 0x01]),
        }
        for nombre, carga in casos.items():
            with self.subTest(nombre), self.assertRaises(ErrorProtocolo):
                p.leer_solicitud(carga)

    def test_campos_desconocidos_se_ignoran(self):
        carga = p.solicitud(SESION, 123456789, 3, 'Técnico') + bytes([0x3D, 1, 2, 3, 4, 0x41]) + bytes(8)
        self.assertEqual(p.leer_solicitud(carga), (SESION, 123456789, 3, 'Técnico', b'', 0))

    def test_funciones_de_solicitud_y_aceptacion(self):
        solicitud = p.solicitud(SESION, 123456789, 1, '', funciones=1)
        aceptacion = p.aceptacion(SESION, 1, p.Plataforma.WINDOWS, funciones=1)
        self.assertEqual(solicitud, p.solicitud(SESION, 123456789, 1, '') + b'\x30\x01')
        self.assertEqual(aceptacion, p.aceptacion(SESION, 1, p.Plataforma.WINDOWS) + b'\x20\x01')
        for bits, esperadas in [(1, 1), (0x80000000, 0), (0xffffffff, 255)]:
            with self.subTest(bits=bits):
                carga = p.solicitud(SESION, 123456789, 1, '', funciones=bits)
                self.assertEqual(p.leer_solicitud(carga)[-1], esperadas)
                self.assertEqual(p.leer_aceptacion(p.aceptacion(SESION, 1, funciones=bits))[-1], esperadas)
        for invalido in [1 << 32, b'x']:
            with self.subTest(invalido=invalido):
                with self.assertRaises(ErrorProtocolo):
                    p.leer_solicitud(solicitud + p.codificar((6, invalido)))
                with self.assertRaises(ErrorProtocolo):
                    p.leer_aceptacion(aceptacion + p.codificar((4, invalido)))
        with self.assertRaises(ErrorProtocolo):
            p.leer_solicitud(solicitud + b'\x35' + bytes(4))
        with self.assertRaises(ErrorProtocolo):
            p.leer_aceptacion(aceptacion + b'\x25' + bytes(4))

    def test_nombre_se_recorta_sin_partir_caracteres(self):
        carga = p.solicitud(SESION, 123456789, 1, 'ñ' * 40)
        self.assertEqual(p.leer_solicitud(carga)[3], 'ñ' * 32)

    def test_hello_y_welcome(self):
        token = bytes(range(32))
        self.assertEqual(p.leer_hello(p.hello(token, '0.1.0')), (1, token, '0.1.0', 0))
        self.assertEqual(p.leer_hello(p.hello(token, capabilities=3))[-1], p.KR_CAP_MULTI_SESSION | p.KR_CAP_PRECHAT)
        for value in (b'x', 2**32):
            with self.assertRaises(p.ErrorProtocolo):
                p.leer_hello(p.hello(token) + p.codificar((4, value)))
        with self.assertRaises(p.ErrorProtocolo):
            p.leer_hello(p.hello(token) + b'\x25' + bytes(4))
        for bad in (-1, 2**32, '1'):
            with self.assertRaises(ValueError):
                p.hello(token, capabilities=bad)
        for mala in [p.hello(bytes(32)), p.hello(token[:31]), p.codificar((1, 1))]:
            with self.assertRaises(ErrorProtocolo):
                p.leer_hello(mala)
        self.assertEqual(p.leer_welcome(p.welcome(123456789, 20)), (123456789, 20))
        with self.assertRaises(ValueError):
            p.welcome(123, 20)
        with self.assertRaises(ErrorProtocolo):
            p.leer_welcome(p.codificar((1, 123456789), (2, 4)))

    def test_aceptacion_rechazo_y_cierre(self):
        self.assertEqual(p.leer_aceptacion(p.aceptacion(SESION, 1)), (SESION, 1, p.Plataforma.SIN_INDICAR, 0))
        # Entrada 038: plataforma del receptor; lo desconocido se lee como «sin indicar».
        self.assertEqual(p.aceptacion(SESION, 7, p.Plataforma.ANDROID).hex(),
                         '0a10' + SESION.hex() + '10071802')
        self.assertEqual(p.leer_aceptacion(p.aceptacion(SESION, 7, 2))[2], p.Plataforma.ANDROID)
        self.assertEqual(p.leer_aceptacion(p.codificar((1, SESION), (2, 1), (3, 7)))[2], p.Plataforma.SIN_INDICAR)
        self.assertEqual(p.leer_aceptacion(p.codificar((1, SESION), (2, 1), (3, 1 << 40)))[2], p.Plataforma.SIN_INDICAR)
        with self.assertRaises(ErrorProtocolo):
            p.leer_aceptacion(p.codificar((1, SESION)))  # sin permisos
        self.assertEqual(p.leer_rechazo(p.rechazo(SESION, Rechazo.NO_CONECTADO)), (SESION, Rechazo.NO_CONECTADO))
        with self.assertRaises(ErrorProtocolo):
            p.leer_rechazo(p.codificar((1, SESION), (2, 7)))
        self.assertEqual(p.leer_cierre(p.cierre(SESION, 3)), (SESION, 3))
        with self.assertRaises(ErrorProtocolo):
            p.leer_cierre(p.codificar((1, SESION), (2, 4)))

    def test_video(self):
        carga = p.video(SESION, 7, 1920, 1080, True, b'\x01' * 1000)
        self.assertEqual(p.leer_video(carga), (SESION, True))
        self.assertEqual(p.leer_video(p.video(SESION, 8, 640, 480, False, b'\x02')), (SESION, False))
        for mala in [p.video(SESION, 1, 0, 480, False, b'x'), p.video(SESION, 1, 9000, 480, False, b'x'),
                     p.video(SESION, 1, 640, 480, False, b''), p.codificar((1, SESION), (3, 640), (4, 480))]:
            with self.assertRaises(ErrorProtocolo):
                p.leer_video(mala)

    def test_video_ack(self):
        self.assertEqual(p.video_ack(SESION, 150), b'\x0a\x10' + SESION + b'\x10\x96\x01')
        for secuencia in [0, 1, 1 << 32, (1 << 64) - 1]:
            self.assertEqual(p.leer_video_ack(p.video_ack(SESION, secuencia)), (SESION, secuencia))
        for mala in [p.video_ack(SESION[:-1], 1), p.video_ack(bytes(16), 1), p.codificar((1, SESION), (2, b'x')),
                     b'\x0a\x10' + SESION + b'\x11' + bytes(8),
                     b'\x0a\x10' + SESION + b'\x10' + b'\x80' * 9 + b'\x02']:  # 2**64
            with self.subTest(mala=mala), self.assertRaises(ErrorProtocolo):
                p.leer_video_ack(mala)
        for secuencia in [-1, 1 << 64]:
            with self.assertRaises(ValueError):
                p.video_ack(SESION, secuencia)

    def test_cursor(self):
        self.assertEqual(p.cursor(SESION, 1, 2, 3, True), b'\x0a\x10' + SESION + b'\x10\x01\x18\x02\x20\x03\x28\x01')
        for valores in [(0, 0, 0, False), (15, 65535, 65535, True), (7, 12, 34, False)]:
            self.assertEqual(p.leer_cursor(p.cursor(SESION, *valores)), (SESION, *valores))
        for mala in [p.cursor(SESION[:-1], 1, 0, 0, True), p.cursor(bytes(16), 1, 0, 0, True),
                     p.cursor(SESION, 16, 0, 0, True), p.cursor(SESION, 0, 65536, 0, True),
                     p.cursor(SESION, 0, 0, 65536, True), p.cursor(SESION, 0, 0, 0, 2),
                     p.codificar((1, SESION), (3, b'x')), b'\x0a\x10' + SESION + b'\x15' + bytes(4)]:
            with self.subTest(mala=mala), self.assertRaises(ErrorProtocolo):
                p.leer_cursor(mala)
