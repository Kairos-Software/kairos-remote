"""El cliente de la app Android (app_movil/Relay.kt) contra el relay real, en la JVM de la PC.

Necesita el jar que arma app_movil/pruebas/probar.ps1 (variable KAIROS_PRUEBA_ANDROID_JAR) y Java.
Sin eso, se saltea: `manage.py test` sigue funcionando en una PC sin Kotlin.
"""
import asyncio
import os
import shutil
import unittest

from django.test import TestCase

from dispositivos.models import Equipo
from dispositivos.servicios import hash_token
from relay import protocolo as p
from relay.protocolo import Cierre, Evento, Plataforma, Rechazo, Tipo
from relay.servidor import Relay
from relay.tests.test_servidor import Cliente

JAR = os.environ.get('KAIROS_PRUEBA_ANDROID_JAR', '')
JAVA = shutil.which('java') or ''
TOKEN_CELULAR = b'\x21' * 32
TOKEN_PC = b'\x22' * 32
TOKEN_OTRA_PC = b'\x23' * 32


@unittest.skipUnless(JAR and os.path.isfile(JAR) and JAVA, 'falta el jar de app_movil/pruebas/probar.ps1 o Java')
class ClienteAndroidTests(TestCase):
    @classmethod
    def setUpTestData(cls):
        Equipo.objects.create(token_hash=hash_token(TOKEN_CELULAR), codigo=817315785, nombre_equipo='moto g75 5G',
                              sistema='android')
        Equipo.objects.create(token_hash=hash_token(TOKEN_PC), codigo=960833734, nombre_equipo='CAJA-01')
        Equipo.objects.create(token_hash=hash_token(TOKEN_OTRA_PC), codigo=910958341, nombre_equipo='CAJA-02')

    async def iniciar(self):
        self.relay = Relay()
        self.servidor = await asyncio.start_server(self.relay.atender, '127.0.0.1', 0)
        self.puerto = self.servidor.sockets[0].getsockname()[1]
        self.extras = []

    async def terminar(self):
        for c in self.extras:
            c.cerrar()
        self.servidor.close()
        await asyncio.sleep(0.05)
        for tarea in list(self.relay.tareas):
            tarea.cancel()

    async def celular(self, modo, destino=None, token=TOKEN_CELULAR, clave=None):
        args = [JAVA, '-cp', JAR, 'ar.com.grupokairos.remote.ClientePruebaKt', str(self.puerto), token.hex(), modo]
        if destino:
            args.append(str(destino))
        if clave:
            args.append(clave)
        return await asyncio.create_subprocess_exec(*args, stdout=asyncio.subprocess.PIPE,
                                                    stderr=asyncio.subprocess.STDOUT)

    async def renglon(self, proceso, espera=20):
        linea = await asyncio.wait_for(proceso.stdout.readline(), espera)
        return linea.decode('utf-8').strip()

    async def hasta_el_fin(self, proceso):
        renglones = []
        while True:
            r = await self.renglon(proceso)
            if not r:
                break
            renglones.append(r)
            if r == 'FIN':
                break
        self.assertEqual(await asyncio.wait_for(proceso.wait(), 10), 0, renglones)
        return renglones

    async def pc(self, token=TOKEN_PC):
        c = await Cliente.abrir(self.puerto)
        self.extras.append(c)
        c.enviar(Tipo.HELLO, p.hello(token, '0.1.0'))
        tipo, _ = await c.recibir()
        self.assertEqual(tipo, Tipo.WELCOME)
        return c

    async def pc_extra(self):
        return await self.pc(TOKEN_OTRA_PC)

    async def test_ver_la_pc_desde_el_celular(self):
        await self.iniciar()
        pc = await self.pc()
        cel = await self.celular('ver', 960833734)
        self.assertEqual(await self.renglon(cel), 'WELCOME 817315785')
        self.assertEqual(await self.renglon(cel), 'PEDIDO')
        tipo, carga = await pc.recibir(espera=10)
        self.assertEqual(tipo, Tipo.SESSION_REQUEST)
        sesion, destino, permisos, tecnico, _, funciones = p.leer_solicitud(carga)
        self.assertEqual(funciones, p.FUNCION_FLUJO)  # El receptor anterior puede omitirlo al aceptar.
        self.assertEqual((destino, permisos), (960833734, p.PERM_VER | p.PERM_CONTROL | p.PERM_PORTAPAPELES))
        self.assertIn('817 315 785', tecnico)  # el relay pone el ID verificado del celular
        pc.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sesion, p.PERM_VER))
        self.assertEqual(await self.renglon(cel), 'ACEPTADA 1')
        pc.enviar(Tipo.VIDEO, p.video(sesion, 1, 1366, 768, True, b'\x10\x02\x00\x9d\x01\x2a'))
        pc.enviar(Tipo.VIDEO, p.video(sesion, 2, 1366, 768, False, b'\x31\x02\x00'))
        self.assertEqual(await self.renglon(cel), 'VIDEO 1366x768 clave=true bytes=6 secuencia=1')
        self.assertEqual(await self.renglon(cel), 'VIDEO 1366x768 clave=false bytes=3 secuencia=2')
        self.assertEqual(await self.renglon(cel), 'TERMINADO NINGUNO')
        tipo, carga = await pc.recibir(espera=10)
        self.assertEqual(tipo, Tipo.CLOSE)
        self.assertEqual(p.leer_cierre(carga), (sesion, Cierre.USUARIO))
        self.assertEqual(await self.hasta_el_fin(cel), ['DESCONECTADO', 'FIN'])
        await self.terminar()

    async def test_flujo_visor_android(self):
        await self.iniciar()
        pc = await self.pc()
        cel = await self.celular('ver', 960833734)
        await self.renglon(cel)
        await self.renglon(cel)
        _, carga = await pc.recibir(espera=10)
        sesion = p.leer_solicitud(carga)[0]
        pc.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sesion, p.PERM_VER, funciones=p.FUNCION_FLUJO))
        self.assertEqual(await self.renglon(cel), 'ACEPTADA 1')
        pc.enviar(Tipo.CURSOR, p.cursor(sesion, 2, 0, 65535, True))
        self.assertEqual(await self.renglon(cel), 'CURSOR 2 0 65535 true')
        for n in (0, 1):
            pc.enviar(Tipo.VIDEO, p.video(sesion, n, 800, 600, n == 0, b'video'))
            self.assertTrue((await self.renglon(cel)).endswith(f'secuencia={n}'))
            self.assertEqual(await pc.recibir(espera=10), (Tipo.VIDEO_ACK, p.video_ack(sesion, n)))
        self.assertEqual(await self.renglon(cel), 'TERMINADO NINGUNO')
        await self.hasta_el_fin(cel)
        await self.terminar()

    async def test_flujo_asistido_android(self):
        await self.iniciar()
        cel = await self.celular('asistido')
        await self.renglon(cel)
        pc = await self.pc()
        sesion = os.urandom(16)
        pc.enviar(Tipo.SESSION_REQUEST, p.solicitud(sesion, 817315785, 1, '', funciones=p.FUNCION_FLUJO))
        tipo, carga = await pc.recibir(espera=10)
        self.assertEqual((tipo, p.leer_aceptacion(carga)),
                         (Tipo.SESSION_ACCEPT, (sesion, 1, Plataforma.ANDROID, p.FUNCION_FLUJO)))
        self.assertEqual(await pc.recibir(espera=10), (Tipo.CURSOR, p.cursor(sesion, 0, 0, 0, False)))
        for _ in range(2):
            self.assertEqual((await pc.recibir(espera=10))[0], Tipo.VIDEO)
        pc.enviar(Tipo.VIDEO_ACK, p.video_ack(sesion, 2))
        self.assertEqual([await self.renglon(cel) for _ in range(5)][-1], 'ACK 2')
        pc.enviar(Tipo.CLOSE, p.cierre(sesion, Cierre.USUARIO))
        await self.hasta_el_fin(cel)
        await self.terminar()

    async def test_rechazo_y_equipo_no_conectado(self):
        await self.iniciar()
        pc = await self.pc()
        cel = await self.celular('pedir', 960833734)
        self.assertEqual(await self.renglon(cel), 'WELCOME 817315785')
        self.assertEqual(await self.renglon(cel), 'PEDIDO')
        tipo, carga = await pc.recibir(espera=10)
        sesion = p.leer_solicitud(carga)[0]
        pc.enviar(Tipo.SESSION_REJECT, p.rechazo(sesion, Rechazo.RECHAZADA))
        self.assertEqual(await self.renglon(cel), 'RECHAZADA 1')
        self.assertEqual(await self.hasta_el_fin(cel), ['DESCONECTADO', 'FIN'])

        cel = await self.celular('pedir', 123456789)   # ID que no existe
        self.assertEqual(await self.renglon(cel), 'WELCOME 817315785')
        self.assertEqual(await self.renglon(cel), 'PEDIDO')
        self.assertEqual(await self.renglon(cel), 'RECHAZADA 5')
        self.assertEqual(await self.hasta_el_fin(cel), ['DESCONECTADO', 'FIN'])
        await self.terminar()

    async def test_la_pc_termina_y_el_celular_se_entera(self):
        await self.iniciar()
        pc = await self.pc()
        cel = await self.celular('ver', 960833734)
        await self.renglon(cel)
        await self.renglon(cel)
        tipo, carga = await pc.recibir(espera=10)
        sesion = p.leer_solicitud(carga)[0]
        pc.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sesion, p.PERM_VER))
        self.assertEqual(await self.renglon(cel), 'ACEPTADA 1')
        pc.enviar(Tipo.CLOSE, p.cierre(sesion, Cierre.USUARIO))   # la PC pulsa Finalizar
        self.assertEqual(await self.renglon(cel), 'CERRADA 1 corte=false')
        self.assertEqual(await self.hasta_el_fin(cel), ['DESCONECTADO', 'FIN'])
        await self.terminar()

    async def test_el_celular_rechaza_con_solicitudes_apagadas(self):
        """Con «Aceptar solicitudes» apagado, el teléfono responde bloqueado."""
        await self.iniciar()
        cel = await self.celular('esperar')
        self.assertEqual(await self.renglon(cel), 'WELCOME 817315785')
        pc = await self.pc()
        sesion = os.urandom(16)
        pc.enviar(Tipo.SESSION_REQUEST, p.solicitud(sesion, 817315785, p.PERM_VER, ''))
        renglon = await self.renglon(cel)
        self.assertTrue(renglon.startswith('SOLICITUD 960 833 734') and renglon.endswith(' 1 prueba=0 rol=PREGUNTANDO'), renglon)
        self.assertEqual(await self.renglon(cel), 'RECHACE')
        tipo, carga = await pc.recibir(espera=10)
        self.assertEqual(tipo, Tipo.SESSION_REJECT)
        self.assertEqual(p.leer_rechazo(carga), (sesion, Rechazo.BLOQUEADO))
        self.assertEqual(await self.hasta_el_fin(cel), ['DESCONECTADO', 'FIN'])
        await self.terminar()

    async def pedir_al_celular(self, pc, permisos=7, prueba=b''):
        sesion = os.urandom(16)
        pc.enviar(Tipo.SESSION_REQUEST, p.solicitud(sesion, 817315785, permisos, '', prueba))
        return sesion

    async def test_la_pc_ve_y_controla_el_celular(self):
        """Entrada 038: el teléfono acepta, manda video, traduce mouse y teclado y comparte el portapapeles."""
        await self.iniciar()
        cel = await self.celular('asistido')
        self.assertEqual(await self.renglon(cel), 'WELCOME 817315785')
        pc = await self.pc()
        sesion = await self.pedir_al_celular(pc)
        self.assertTrue((await self.renglon(cel)).endswith(' 7 prueba=0 rol=PREGUNTANDO'))
        self.assertEqual(await self.renglon(cel), 'ACEPTE 7')
        tipo, carga = await pc.recibir(espera=10)
        self.assertEqual((tipo, p.leer_aceptacion(carga)), (Tipo.SESSION_ACCEPT, (sesion, 7, Plataforma.ANDROID, 0)))
        self.assertEqual(await self.renglon(cel), 'VIDEO_CLAVE true')
        self.assertEqual(await self.renglon(cel), 'VIDEO_DELTA true')
        for secuencia, clave in ((1, True), (2, False)):
            tipo, carga = await pc.recibir(espera=10)
            self.assertEqual(tipo, Tipo.VIDEO)
            c = p.campos(carga)
            self.assertEqual((c[2][1], c[3][1], c[4][1], bool(c.get(5, (0, 0))[1])), (secuencia, 720, 1600, clave))
        # Otra solicitud mientras tanto: ocupado.
        otra = await self.pc_extra()
        sesion_otra = await self.pedir_al_celular(otra)
        tipo, carga = await otra.recibir(espera=10)
        self.assertEqual(p.leer_rechazo(carga), (sesion_otra, Rechazo.OCUPADO))

        eventos = [
            (p.input_evento(sesion, Evento.BAJAR, x=32768, y=16384, boton=1), None),
            (p.input_evento(sesion, Evento.SUBIR, x=32768, y=16384, boton=1), 'TOQUE 0.50 0.25'),
            (p.input_evento(sesion, Evento.TECLA_ABAJO, tecla=0xA6), 'ATRAS'),
            (p.input_evento(sesion, Evento.TECLA_ABAJO, tecla=0xAC), 'INICIO'),
            (p.input_evento(sesion, Evento.TECLA_ABAJO, tecla=0x5D), 'RECIENTES'),
            (p.input_evento(sesion, Evento.TEXTO, texto='ñandú'), 'TEXTO ñandú'),
            (p.input_evento(sesion, Evento.TECLA_ABAJO, tecla=0xA2), None),
            (p.input_evento(sesion, Evento.TECLA_ABAJO, tecla=ord('V')), 'PEGAR'),
            (p.input_evento(sesion, Evento.BAJAR, x=1, y=1, boton=2), 'ATRAS'),
        ]
        for trama, esperado in eventos:
            pc.enviar(Tipo.INPUT, trama)
            renglon = await self.renglon(cel)
            if esperado is None:
                self.assertTrue(renglon.startswith('SIN_ACCION'), renglon)
            else:
                self.assertEqual(renglon, esperado)
        pc.enviar(Tipo.CLIPBOARD, p.portapapeles(sesion, 'desde la PC'))
        self.assertEqual(await self.renglon(cel), 'PORTAPAPELES desde la PC')
        self.assertEqual(await self.renglon(cel), 'PORTAPAPELES_ENVIADO')
        self.assertEqual(await pc.recibir(espera=10), (Tipo.CLIPBOARD, p.portapapeles(sesion, 'desde el celular')))
        pc.enviar(Tipo.CLOSE, p.cierre(sesion, Cierre.USUARIO))
        self.assertEqual(await self.renglon(cel), 'CERRADA 1 corte=false')
        self.assertEqual(await self.hasta_el_fin(cel), ['DESCONECTADO', 'FIN'])
        await self.terminar()

    async def test_solo_ver_no_llega_el_control_al_celular(self):
        """Si se pidió solo ver, el relay no reenvía INPUT ni CLIPBOARD al teléfono."""
        await self.iniciar()
        cel = await self.celular('asistido')
        await self.renglon(cel)
        pc = await self.pc()
        sesion = await self.pedir_al_celular(pc, permisos=p.PERM_VER)
        await self.renglon(cel)
        self.assertEqual(await self.renglon(cel), 'ACEPTE 1')
        tipo, carga = await pc.recibir(espera=10)
        self.assertEqual(p.leer_aceptacion(carga)[1:], (1, Plataforma.ANDROID, 0))
        pc.enviar(Tipo.INPUT, p.input_evento(sesion, Evento.TECLA_ABAJO, tecla=0xA6))
        pc.enviar(Tipo.CLIPBOARD, p.portapapeles(sesion, 'no debería llegar'))
        pc.enviar(Tipo.CLOSE, p.cierre(sesion, Cierre.USUARIO))
        renglones = [await self.renglon(cel) for _ in range(3)]
        self.assertEqual(renglones, ['VIDEO_CLAVE true', 'VIDEO_DELTA true', 'CERRADA 1 corte=false'])
        self.assertEqual(await self.hasta_el_fin(cel), ['DESCONECTADO', 'FIN'])
        await self.terminar()

    async def test_entrar_al_celular_con_contrasena(self):
        await self.iniciar()
        cel = await self.celular('asistido', 1, clave='Clave-Celular-2026')
        await self.renglon(cel)
        pc = await self.pc()
        sesion = await self.pedir_al_celular(pc, prueba=p.prueba_acceso('otra-clave-123', 817315785))
        renglon = await self.renglon(cel)
        self.assertTrue(renglon.endswith('prueba=32 rol=PREGUNTANDO'), renglon)
        self.assertEqual(await self.renglon(cel), 'CLAVE_MAL')
        tipo, carga = await pc.recibir(espera=10)
        self.assertEqual(p.leer_rechazo(carga), (sesion, Rechazo.CLAVE_INCORRECTA))
        sesion = await self.pedir_al_celular(pc, prueba=p.prueba_acceso('Clave-Celular-2026', 817315785))
        await self.renglon(cel)
        self.assertEqual(await self.renglon(cel), 'CLAVE_OK')
        self.assertEqual(await self.renglon(cel), 'ACEPTE 7')
        tipo, carga = await pc.recibir(espera=10)
        self.assertEqual(p.leer_aceptacion(carga), (sesion, 7, Plataforma.ANDROID, 0))
        pc.enviar(Tipo.CLOSE, p.cierre(sesion, Cierre.USUARIO))
        renglones = [await self.renglon(cel) for _ in range(3)]
        self.assertEqual(renglones[-1], 'CERRADA 1 corte=false')
        self.assertEqual(await self.hasta_el_fin(cel), ['DESCONECTADO', 'FIN'])
        await self.terminar()

    async def test_token_desconocido_no_recibe_welcome(self):
        await self.iniciar()
        cel = await self.celular('esperar', token=b'\x99' * 32)
        self.assertEqual(await self.hasta_el_fin(cel), ['FIN'])
        await self.terminar()

    async def test_controlar_la_pc_con_contrasena(self):
        """Con la contraseña correcta la PC acepta sola; el celular manda clic, teclas, texto y portapapeles."""
        await self.iniciar()
        pc = await self.pc()
        cel = await self.celular('controlar', 960833734, clave='Clave-Prueba-2026')
        self.assertEqual(await self.renglon(cel), 'WELCOME 817315785')
        self.assertEqual(await self.renglon(cel), 'PEDIDO')
        tipo, carga = await pc.recibir(espera=10)
        sesion, _, permisos, _, prueba, _ = p.leer_solicitud(carga)
        # La PC compara con la prueba que guardó al configurar la contraseña (el vector de PROTOCOLO.md).
        self.assertEqual(prueba.hex(), 'c2b0980d4e38dfe89f87cf6f7ea539e3e323e5ddca0c7a31b90ae2ff70621811')
        pc.enviar(Tipo.SESSION_ACCEPT, p.aceptacion(sesion, permisos))
        self.assertEqual(await self.renglon(cel), 'ACEPTADA 7')
        recibidos = []
        for _ in range(6):
            tipo, carga = await pc.recibir(espera=10)
            recibidos.append((tipo, p.leer_input(carga)[1] if tipo == Tipo.INPUT else p.leer_portapapeles(carga)[1]))
        self.assertEqual(recibidos, [
            (Tipo.INPUT, p.Evento.MOVER), (Tipo.INPUT, p.Evento.BAJAR), (Tipo.INPUT, p.Evento.SUBIR),
            (Tipo.INPUT, p.Evento.TECLA_ABAJO), (Tipo.INPUT, p.Evento.TEXTO), (Tipo.CLIPBOARD, 'desde el celular'),
        ])
        self.assertEqual(await self.renglon(cel), 'PORTAPAPELES_ENVIADO')
        pc.enviar(Tipo.CLIPBOARD, p.portapapeles(sesion, 'copiado en la PC'))
        self.assertEqual(await self.renglon(cel), 'PORTAPAPELES copiado en la PC')
        tipo, carga = await pc.recibir(espera=10)
        self.assertEqual((tipo, p.leer_cierre(carga)), (Tipo.CLOSE, (sesion, Cierre.USUARIO)))
        self.assertEqual(await self.hasta_el_fin(cel), ['DESCONECTADO', 'FIN'])
        await self.terminar()

    async def test_contrasena_incorrecta(self):
        await self.iniciar()
        pc = await self.pc()
        cel = await self.celular('pedir', 960833734, clave='otra-clave-mala')
        await self.renglon(cel)
        await self.renglon(cel)
        tipo, carga = await pc.recibir(espera=10)
        sesion = p.leer_solicitud(carga)[0]
        pc.enviar(Tipo.SESSION_REJECT, p.rechazo(sesion, Rechazo.CLAVE_INCORRECTA))
        self.assertEqual(await self.renglon(cel), 'RECHAZADA 6')
        self.assertEqual(await self.hasta_el_fin(cel), ['DESCONECTADO', 'FIN'])
        await self.terminar()
