// Cliente del relay de la app Android (app_movil/Relay.kt) manejado desde la PC, para la prueba de
// punta a punta relay/tests/test_cliente_android.py. Imprime un renglón por evento.
//
//   java -cp pruebas.jar ar.com.grupokairos.remote.ClientePruebaKt PUERTO TOKEN_HEX MODO [DESTINO]
//
// MODO ver: pide la sesión a DESTINO y la termina después de recibir dos fotogramas.
// MODO pedir: pide la sesión a DESTINO y espera la respuesta.
// MODO esperar: solo se conecta (prueba el rechazo automático de solicitudes).
// MODO controlar: pide con la contraseña CLAVE (quinto argumento) y, al ser aceptado, manda un clic,
// una tecla, texto y el portapapeles; termina cuando recibe el portapapeles del otro equipo.
package ar.com.grupokairos.remote

import java.net.InetSocketAddress
import java.net.Socket
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import kotlin.system.exitProcess

private fun decir(texto: String) {
    println(texto)
    System.out.flush()
}

fun main(args: Array<String>) {
    val puerto = args[0].toInt()
    val token = ByteArray(32) { args[1].substring(it * 2, it * 2 + 2).toInt(16).toByte() }
    val modo = args[2]
    val destino = args.getOrNull(3)?.toLong() ?: 0L
    val clave = args.getOrNull(4).orEmpty()
    val fin = CountDownLatch(1)
    var videos = 0
    lateinit var cliente: ClienteRelay
    cliente = ClienteRelay({
        // Sin TLS: solo hacia 127.0.0.1, como permite el protocolo para pruebas.
        Socket().apply { connect(InetSocketAddress("127.0.0.1", puerto), 5000) }
    }, token, "0.2.0-prueba", object : ClienteRelay.Oyente {
        override fun estado(conectado: Boolean) {
            if (!conectado) { decir("DESCONECTADO"); return }
            decir("WELCOME ${cliente.codigo}")
            val prueba = if (clave.isEmpty()) ByteArray(0) else Protocolo.pruebaAcceso(clave, destino)
            if (modo != "esperar") decir(if (cliente.pedir(destino, prueba)) "PEDIDO" else "NO_PEDIDO")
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
            if (++videos == 2) { cliente.terminar(); decir("TERMINADO ${cliente.rol}"); fin.countDown() }
        }
        override fun cerrada(motivo: Int, porCorte: Boolean) { decir("CERRADA $motivo corte=$porCorte"); fin.countDown() }
        override fun portapapeles(texto: String) { decir("PORTAPAPELES $texto"); cliente.terminar(); fin.countDown() }
    })
    cliente.iniciar()
    val terminado = fin.await(if (modo == "esperar") 4 else 15, TimeUnit.SECONDS)
    Thread.sleep(300)  // que salga el CLOSE antes de cortar
    cliente.detener()
    decir("FIN")
    exitProcess(if (terminado || modo == "esperar") 0 else 2)
}
