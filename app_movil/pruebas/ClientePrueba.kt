// Cliente del relay de la app Android (app_movil/Relay.kt) manejado desde la PC, para la prueba de
// punta a punta relay/tests/test_cliente_android.py. Imprime un renglón por evento.
//
//   java -cp pruebas.jar ar.com.grupokairos.remote.ClientePruebaKt PUERTO TOKEN_HEX MODO [DESTINO]
//
// MODO ver: pide la sesión a DESTINO y la termina después de recibir dos fotogramas.
// MODO pedir: pide la sesión a DESTINO y espera la respuesta.
// MODO esperar: solo se conecta y rechaza las solicitudes («Aceptar solicitudes» apagado).
// MODO controlar: pide con la contraseña CLAVE (quinto argumento) y, al ser aceptado, manda un clic,
// una tecla, texto y el portapapeles; termina cuando recibe el portapapeles del otro equipo.
// MODO asistido (entrada 038): acepta la solicitud como el teléfono asistido (si llega con prueba,
// la compara con CLAVE), manda dos fotogramas, imprime la acción de Android que corresponde a cada
// INPUT (Gestos.kt) y devuelve el portapapeles. Termina cuando el otro equipo cierra.
package ar.com.grupokairos.remote

import java.net.InetSocketAddress
import java.net.Socket
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import kotlin.system.exitProcess

// Siempre UTF-8 (la consola de Windows usaría cp1252 y la prueba de Python lee UTF-8).
private val salida = java.io.PrintStream(java.io.FileOutputStream(java.io.FileDescriptor.out), true, "UTF-8")

private fun decir(texto: String) {
    salida.println(texto)
    salida.flush()
}

fun main(args: Array<String>) {
    val puerto = args[0].toInt()
    val token = ByteArray(32) { args[1].substring(it * 2, it * 2 + 2).toInt(16).toByte() }
    val modo = args[2]
    val destino = args.getOrNull(3)?.toLong() ?: 0L
    val clave = args.getOrNull(4).orEmpty()
    val fin = CountDownLatch(1)
    var videos = 0
    val traductor = Traductor()
    val intentos = Acceso.Intentos()
    lateinit var cliente: ClienteRelay
    cliente = ClienteRelay({
        // Sin TLS: solo hacia 127.0.0.1, como permite el protocolo para pruebas.
        Socket().apply { connect(InetSocketAddress("127.0.0.1", puerto), 5000) }
    }, token, "0.2.0-prueba", object : ClienteRelay.Oyente {
        override fun estado(conectado: Boolean) {
            if (!conectado) { decir("DESCONECTADO"); return }
            decir("WELCOME ${cliente.codigo}")
            if (modo == "esperar" || modo == "asistido") return
            val prueba = if (clave.isEmpty()) ByteArray(0) else Protocolo.pruebaAcceso(clave, destino)
            decir(if (cliente.pedir(destino, prueba)) "PEDIDO" else "NO_PEDIDO")
            // Pedir dos veces seguidas no se permite.
            if (modo == "pedir" && cliente.pedir(destino)) decir("PEDIDO_DOBLE")
        }
        override fun aceptada(permisos: Int) {
            decir("ACEPTADA $permisos")
            if (modo == "pedir") fin.countDown()
            if (modo == "controlar") {
                cliente.enviarInput(Protocolo.EV_MOVER, 32768, 16384)
                cliente.enviarInput(Protocolo.EV_BAJAR, 32768, 16384, Protocolo.BOTON_IZQUIERDO)
                cliente.enviarInput(Protocolo.EV_SUBIR, 32768, 16384, Protocolo.BOTON_IZQUIERDO)
                cliente.enviarInput(Protocolo.EV_TECLA_ABAJO, tecla = 0x0D)
                cliente.enviarInput(Protocolo.EV_TEXTO, texto = "ñandú")
                decir(if (cliente.enviarPortapapeles("desde el celular")) "PORTAPAPELES_ENVIADO" else "SIN_PORTAPAPELES")
            }
        }
        override fun rechazada(motivo: Int) { decir("RECHAZADA $motivo"); fin.countDown() }
        override fun video(v: Protocolo.Video) {
            decir("VIDEO ${v.ancho}x${v.alto} clave=${v.clave} bytes=${v.datos.size} secuencia=${v.secuencia}")
            cliente.mostrado(v.sesion, v.secuencia)
            if (++videos == 2) { cliente.terminar(); decir("TERMINADO ${cliente.rol}"); fin.countDown() }
        }
        override fun cursor(c: Protocolo.Cursor) { decir("CURSOR "+c.forma+" "+c.x+" "+c.y+" "+c.visible) }
        override fun acuse(secuencia: Long) { decir("ACK "+secuencia) }
        override fun cerrada(motivo: Int, porCorte: Boolean) { decir("CERRADA $motivo corte=$porCorte"); fin.countDown() }
        override fun portapapeles(texto: String) {
            decir("PORTAPAPELES $texto")
            if (modo == "asistido") { decir(if (cliente.enviarPortapapeles("desde el celular")) "PORTAPAPELES_ENVIADO" else "SIN_PORTAPAPELES"); return }
            cliente.terminar(); fin.countDown()
        }
        override fun solicitud(s: Protocolo.Solicitud) {
            decir("SOLICITUD ${s.tecnico} ${s.permisos} prueba=${s.prueba.size} rol=${cliente.rol}")
            if (modo != "asistido") { cliente.rechazar(Protocolo.RECHAZO_BLOQUEADO); decir("RECHACE"); return }
            if (s.prueba.isNotEmpty()) {
                val bien = !intentos.bloqueado() && clave.isNotEmpty() &&
                    Acceso.iguales(Protocolo.pruebaAcceso(clave, cliente.codigo), s.prueba)
                if (!bien) { intentos.fallo(); cliente.rechazar(Protocolo.RECHAZO_CLAVE_INCORRECTA); decir("CLAVE_MAL"); return }
                decir("CLAVE_OK")
            }
            decir(if (cliente.aceptar(Protocolo.PERM_PEDIDOS)) "ACEPTE ${cliente.permisos}" else "NO_ACEPTE")
            decir("VIDEO_CLAVE ${cliente.enviarVideo(720, 1600, true, byteArrayOf(0x10, 0x02, 0x00, 0x9d.toByte(), 0x01, 0x2a))}")
            decir("VIDEO_DELTA ${cliente.enviarVideo(720, 1600, false, byteArrayOf(0x31, 0x02, 0x00))}")
        }
        override fun entrada(e: Protocolo.Entrada) {
            decir(when (val a = traductor.procesar(e)) {
                null -> "SIN_ACCION ${e.tipo}"
                is Accion.Toque -> "TOQUE %.2f %.2f".format(java.util.Locale.ROOT, a.x, a.y)
                is Accion.Deslizar -> "DESLIZAR ${a.puntos.size}"
                is Accion.Texto -> "TEXTO ${a.texto}"
                else -> a.javaClass.simpleName.uppercase()
            })
        }
    })
    cliente.iniciar()
    val terminado = fin.await(if (modo == "esperar") 4 else 20, TimeUnit.SECONDS)
    Thread.sleep(300)  // que salga el CLOSE antes de cortar
    cliente.detener()
    decir("FIN")
    exitProcess(if (terminado || modo == "esperar") 0 else 2)
}
