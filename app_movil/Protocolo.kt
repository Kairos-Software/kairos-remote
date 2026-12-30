// Protocolo de aplicación Kairos (motor/PROTOCOLO.md) del lado de la app Android.
//
// Tramas de 8 bytes de cabecera ("KR", versión, tipo, longitud big-endian) y los mensajes de
// motor/proto/kairos.proto con un Protocol Buffers mínimo (enteros varint y bytes), con las mismas
// validaciones que relay/protocolo.py y motor/src/messages.cpp. Este archivo no usa nada de
// Android: se compila y se prueba también en la PC (app_movil/pruebas).
package ar.com.grupokairos.remote

import java.io.ByteArrayOutputStream

class ErrorProtocolo(motivo: String) : Exception(motivo)

object Protocolo {
    const val VERSION = 1
    const val CABECERA = 8
    const val MAX_CARGA = 4 * 1024 * 1024
    const val TAM_SESION = 16
    const val TAM_TOKEN = 32
    const val TAM_PRUEBA = 32
    const val MAX_TEXTO_INPUT = 64
    const val MAX_PORTAPAPELES = 262144

    const val HELLO = 1
    const val SESSION_REQUEST = 2
    const val SESSION_ACCEPT = 3
    const val SESSION_REJECT = 4
    const val VIDEO = 5
    const val CLOSE = 6
    const val WELCOME = 7
    const val PING = 8
    const val INPUT = 9
    const val CLIPBOARD = 10
    const val VIDEO_ACK = 11
    const val CURSOR = 12
    const val FEATURE_FLOW = 1

    const val PERM_VER = 1
    const val PERM_CONTROL = 2
    const val PERM_PORTAPAPELES = 4
    const val PERM_TODOS = 31
    /** Lo que pide siempre el técnico (entrada 037): ver, controlar y portapapeles. */
    const val PERM_PEDIDOS = PERM_VER or PERM_CONTROL or PERM_PORTAPAPELES

    // InputEvent.Kind
    const val EV_MOVER = 1
    const val EV_BAJAR = 2
    const val EV_SUBIR = 3
    const val EV_RUEDA = 4
    const val EV_TECLA_ABAJO = 5
    const val EV_TECLA_ARRIBA = 6
    const val EV_TEXTO = 7
    const val BOTON_IZQUIERDO = 1
    const val BOTON_DERECHO = 2

    const val RECHAZO_SIN_MOTIVO = 0
    const val RECHAZO_RECHAZADA = 1
    const val RECHAZO_SIN_RESPUESTA = 2
    const val RECHAZO_OCUPADO = 3
    const val RECHAZO_BLOQUEADO = 4
    const val RECHAZO_NO_CONECTADO = 5
    const val RECHAZO_CLAVE_INCORRECTA = 6

    const val CIERRE_SIN_MOTIVO = 0
    const val CIERRE_USUARIO = 1
    const val CIERRE_PERMISO_REVOCADO = 2
    const val CIERRE_ERROR = 3

    // SessionAccept.platform (entrada 038)
    const val PLATAFORMA_SIN_INDICAR = 0
    const val PLATAFORMA_WINDOWS = 1
    const val PLATAFORMA_ANDROID = 2

    fun codigoValido(codigo: Long) = codigo in 100_000_000L..999_999_999L

    // ---- Tramas --------------------------------------------------------------------------

    fun trama(tipo: Int, carga: ByteArray = ByteArray(0)): ByteArray {
        require(tipo in HELLO..CURSOR && carga.size <= MAX_CARGA) { "trama inválida" }
        val n = carga.size
        return byteArrayOf(0x4B, 0x52, VERSION.toByte(), tipo.toByte(),
            (n ushr 24).toByte(), (n ushr 16).toByte(), (n ushr 8).toByte(), n.toByte()) + carga
    }

    /**
     * Arma tramas a partir de los bytes que llegan de la red, en pedazos de cualquier tamaño.
     * Rechaza en cuanto un byte de cabecera es inválido, sin esperar la cabecera completa.
     */
    class Lector {
        private val cabecera = ByteArray(CABECERA)
        private var enCabecera = 0
        private var tipo = 0
        private var carga: ByteArray? = null
        private var enCarga = 0
        private val listas = ArrayDeque<Pair<Int, ByteArray>>()

        fun agregar(datos: ByteArray, desde: Int = 0, cantidad: Int = datos.size) {
            var i = desde
            val fin = desde + cantidad
            while (i < fin) {
                val c = carga
                if (c == null) {
                    val b = datos[i++]
                    validarByte(enCabecera, b)
                    cabecera[enCabecera++] = b
                    if (enCabecera == CABECERA) {
                        val n = ((cabecera[4].toLong() and 0xFF) shl 24) or ((cabecera[5].toLong() and 0xFF) shl 16) or
                            ((cabecera[6].toLong() and 0xFF) shl 8) or (cabecera[7].toLong() and 0xFF)
                        if (n > MAX_CARGA) throw ErrorProtocolo("trama demasiado grande")
                        tipo = cabecera[3].toInt()
                        enCabecera = 0
                        if (n == 0L) listas.addLast(tipo to ByteArray(0))
                        else { carga = ByteArray(n.toInt()); enCarga = 0 }
                    }
                } else {
                    val k = minOf(fin - i, c.size - enCarga)
                    System.arraycopy(datos, i, c, enCarga, k)
                    i += k
                    enCarga += k
                    if (enCarga == c.size) { listas.addLast(tipo to c); carga = null }
                }
            }
        }

        /** Próxima trama completa (tipo, carga) o null. */
        fun siguiente(): Pair<Int, ByteArray>? = listas.removeFirstOrNull()

        private fun validarByte(pos: Int, b: Byte) {
            val v = b.toInt() and 0xFF
            when (pos) {
                0 -> if (v != 0x4B) throw ErrorProtocolo("marca inválida")
                1 -> if (v != 0x52) throw ErrorProtocolo("marca inválida")
                2 -> if (v != VERSION) throw ErrorProtocolo("versión no soportada")
                3 -> if (v !in HELLO..CURSOR) throw ErrorProtocolo("tipo de trama desconocido")
                4 -> if (v != 0) throw ErrorProtocolo("trama demasiado grande")  // 4 MiB = 0x00400000
            }
        }
    }

    // ---- Protocol Buffers mínimo -------------------------------------------------------------

    private class Campo(val tipo: Int, val entero: Long, val bytes: ByteArray?)

    private fun ByteArrayOutputStream.varint(valor: Long) {
        var v = valor
        while (true) {
            if (v and 0x7FL.inv() == 0L) { write(v.toInt()); return }
            write(((v and 0x7F) or 0x80).toInt())
            v = v ushr 7
        }
    }

    /** Mensaje con pares (número, valor). Omite ceros y vacíos, como proto3. */
    fun codificar(vararg pares: Pair<Int, Any>): ByteArray {
        val salida = ByteArrayOutputStream()
        for ((numero, valor) in pares) {
            when (valor) {
                is Boolean -> if (valor) { salida.varint((numero shl 3).toLong()); salida.varint(1) }
                is Int -> { require(valor >= 0); if (valor != 0) { salida.varint((numero shl 3).toLong()); salida.varint(valor.toLong()) } }
                is Long -> { require(valor >= 0); if (valor != 0L) { salida.varint((numero shl 3).toLong()); salida.varint(valor) } }
                is String -> codificarBytes(salida, numero, valor.toByteArray(Charsets.UTF_8))
                is ByteArray -> codificarBytes(salida, numero, valor)
                else -> throw IllegalArgumentException("tipo no soportado")
            }
        }
        return salida.toByteArray()
    }

    private fun codificarBytes(salida: ByteArrayOutputStream, numero: Int, valor: ByteArray) {
        if (valor.isEmpty()) return
        salida.varint((numero shl 3 or 2).toLong())
        salida.varint(valor.size.toLong())
        salida.write(valor)
    }

    private fun leerVarint(d: ByteArray, inicio: Int): Pair<Long, Int> {
        var valor = 0L
        var i = inicio
        var desplazamiento = 0
        while (desplazamiento < 70) {
            if (i >= d.size) throw ErrorProtocolo("varint truncado")
            val b = d[i++].toInt() and 0xFF
            if (desplazamiento == 63 && b > 1) throw ErrorProtocolo("varint fuera de rango")
            valor = valor or ((b and 0x7F).toLong() shl desplazamiento)
            if (b and 0x80 == 0) return valor to i
            desplazamiento += 7
        }
        throw ErrorProtocolo("varint demasiado largo")
    }

    /** {número: último valor}. Los campos fijos desconocidos se saltean; grupos y números inválidos se rechazan. */
    private fun campos(d: ByteArray, vararg enteros: Int): Map<Int, Campo> {
        val r = HashMap<Int, Campo>()
        var i = 0
        while (i < d.size) {
            val (clave, j) = leerVarint(d, i)
            i = j
            val numero = clave ushr 3
            val tipo = (clave and 7).toInt()
            if (numero == 0L || numero > 536_870_911L) throw ErrorProtocolo("número de campo inválido")
            if (tipo != 0 && numero.toInt() in enteros) throw ErrorProtocolo("se esperaba un varint")
            when (tipo) {
                0 -> { val (v, k) = leerVarint(d, i); i = k; r[numero.toInt()] = Campo(0, v, null) }
                2 -> {
                    val (largo, k) = leerVarint(d, i)
                    i = k
                    if (largo < 0 || largo > d.size - i) throw ErrorProtocolo("campo truncado")
                    r[numero.toInt()] = Campo(2, 0, d.copyOfRange(i, i + largo.toInt()))
                    i += largo.toInt()
                }
                1, 5 -> {
                    val largo = if (tipo == 1) 8 else 4
                    if (largo > d.size - i) throw ErrorProtocolo("campo truncado")
                    i += largo
                }
                else -> throw ErrorProtocolo("tipo de campo no soportado")
            }
        }
        return r
    }

    private fun entero(c: Map<Int, Campo>, n: Int, maximo: Long = 0xFFFFFFFFL): Long {
        val campo = c[n] ?: return 0
        if (campo.tipo != 0) throw ErrorProtocolo("se esperaba un entero")
        if (campo.entero < 0 || campo.entero > maximo) throw ErrorProtocolo("entero fuera de rango")
        return campo.entero
    }

    private fun bytes(c: Map<Int, Campo>, n: Int): ByteArray {
        val campo = c[n] ?: return ByteArray(0)
        if (campo.tipo != 2) throw ErrorProtocolo("se esperaban bytes")
        return campo.bytes!!
    }

    private fun sesion(c: Map<Int, Campo>): ByteArray {
        val s = bytes(c, 1)
        if (s.size != TAM_SESION || s.all { it.toInt() == 0 }) throw ErrorProtocolo("identificador de sesión inválido")
        return s
    }

    private fun texto(c: Map<Int, Campo>, n: Int, maximo: Int): String {
        val crudo = bytes(c, n)
        if (crudo.size > maximo) throw ErrorProtocolo("texto demasiado largo")
        val dec = Charsets.UTF_8.newDecoder()
        return try { dec.decode(java.nio.ByteBuffer.wrap(crudo)).toString() }
        catch (e: java.nio.charset.CharacterCodingException) { throw ErrorProtocolo("texto con UTF-8 inválido") }
    }

    // ---- Mensajes ----------------------------------------------------------------------------

    class Welcome(val codigo: Long, val ping: Int)
    class Solicitud(val sesion: ByteArray, val destino: Long, val permisos: Int, val tecnico: String,
                    val prueba: ByteArray = ByteArray(0), val funciones: Int = 0)
    class Aceptacion(val sesion: ByteArray, val permisos: Int, val plataforma: Int = PLATAFORMA_SIN_INDICAR, val funciones: Int = 0)
    class Entrada(val sesion: ByteArray, val tipo: Int, val x: Int, val y: Int, val boton: Int, val rueda: Int,
                  val tecla: Int, val texto: String)
    class Rechazo(val sesion: ByteArray, val motivo: Int)
    class Cierre(val sesion: ByteArray, val motivo: Int)
    class Video(val sesion: ByteArray, val secuencia: Long, val ancho: Int, val alto: Int, val clave: Boolean, val datos: ByteArray)

    fun hello(token: ByteArray, versionApp: String): ByteArray {
        require(token.size == TAM_TOKEN)
        return codificar(1 to VERSION, 2 to token, 3 to recortarUtf8(versionApp, 32))
    }

    fun solicitud(sesion: ByteArray, destino: Long, permisos: Int, prueba: ByteArray = ByteArray(0), funciones: Int = 0): ByteArray {
        require(sesion.size == TAM_SESION && codigoValido(destino) && (prueba.isEmpty() || prueba.size == TAM_PRUEBA))
        return codificar(1 to sesion, 2 to destino, 3 to permisos, 5 to prueba, 6 to (funciones and FEATURE_FLOW))
    }

    /** Evento de mouse o teclado (trama INPUT). x e y van de 0 a 65535 sobre la imagen recibida. */
    fun input(sesion: ByteArray, tipo: Int, x: Int = 0, y: Int = 0, boton: Int = 0, rueda: Int = 0, tecla: Int = 0,
              texto: String = ""): ByteArray {
        require(tipo in EV_MOVER..EV_TEXTO && x in 0..65535 && y in 0..65535 && rueda in -1200..1200)
        return codificar(1 to sesion, 2 to tipo, 3 to x, 4 to y, 5 to boton, 6 to ((rueda shl 1) xor (rueda shr 31)),
            7 to tecla, 8 to recortarUtf8(texto, MAX_TEXTO_INPUT))
    }

    /** INPUT recibido, con las mismas reglas que relay/protocolo.py y el motor. */
    fun leerInput(carga: ByteArray): Entrada {
        val c = campos(carga)
        val s = sesion(c)
        val tipo = entero(c, 2).toInt()
        if (tipo !in EV_MOVER..EV_TEXTO) throw ErrorProtocolo("evento desconocido")
        val x = entero(c, 3)
        val y = entero(c, 4)
        val boton = entero(c, 5)
        val tecla = entero(c, 7)
        val z = entero(c, 6)
        val rueda = ((z ushr 1) xor -(z and 1)).toInt()
        val texto = texto(c, 8, MAX_TEXTO_INPUT)
        if (x > 65535 || y > 65535) throw ErrorProtocolo("coordenadas fuera de rango")
        if ((tipo == EV_BAJAR || tipo == EV_SUBIR) && boton !in 1L..3L) throw ErrorProtocolo("botón inválido")
        if (tipo == EV_RUEDA && (rueda == 0 || rueda !in -1200..1200)) throw ErrorProtocolo("rueda fuera de rango")
        if ((tipo == EV_TECLA_ABAJO || tipo == EV_TECLA_ARRIBA) && tecla !in 1L..254L) throw ErrorProtocolo("tecla inválida")
        if (tipo == EV_TEXTO && texto.isEmpty()) throw ErrorProtocolo("texto vacío")
        return Entrada(s, tipo, x.toInt(), y.toInt(), boton.toInt(), rueda, tecla.toInt(), texto)
    }

    fun aceptacion(sesion: ByteArray, permisos: Int, plataforma: Int = PLATAFORMA_ANDROID, funciones: Int = 0): ByteArray {
        require(sesion.size == TAM_SESION && permisos in 1..PERM_TODOS)
        return codificar(1 to sesion, 2 to permisos, 3 to plataforma, 4 to (funciones and FEATURE_FLOW))
    }

    class Cursor(val sesion: ByteArray, val forma: Int, val x: Int, val y: Int, val visible: Boolean)

    fun videoAck(sesion: ByteArray, secuencia: Long): ByteArray {
        require(sesion.size == TAM_SESION && sesion.any { it != 0.toByte() } && secuencia >= 0)
        return codificar(1 to sesion, 2 to secuencia)
    }

    fun leerVideoAck(carga: ByteArray): Pair<ByteArray, Long> {
        val c = campos(carga, 2)
        return sesion(c) to entero(c, 2, Long.MAX_VALUE)
    }

    fun cursor(sesion: ByteArray, forma: Int, x: Int, y: Int, visible: Boolean): ByteArray {
        require(sesion.size == TAM_SESION && sesion.any { it != 0.toByte() })
        require(forma in 0..15 && x in 0..65535 && y in 0..65535)
        return codificar(1 to sesion, 2 to forma, 3 to x, 4 to y, 5 to visible)
    }

    fun leerCursor(carga: ByteArray): Cursor {
        val c = campos(carga, 2, 3, 4, 5)
        return Cursor(sesion(c), entero(c, 2, 15).toInt(), entero(c, 3, 65535).toInt(),
            entero(c, 4, 65535).toInt(), entero(c, 5, 1) == 1L)
    }

    /** Fotograma VP8 que manda el teléfono asistido. */
    fun video(sesion: ByteArray, secuencia: Long, ancho: Int, alto: Int, clave: Boolean, datos: ByteArray): ByteArray {
        require(sesion.size == TAM_SESION && ancho in 1..8192 && alto in 1..8192 && datos.isNotEmpty() &&
            datos.size <= MAX_CARGA - 64)
        return codificar(1 to sesion, 2 to secuencia, 3 to ancho, 4 to alto, 5 to clave, 6 to datos)
    }

    fun portapapeles(sesion: ByteArray, texto: String) = codificar(1 to sesion, 2 to recortarUtf8(texto, MAX_PORTAPAPELES))

    fun leerPortapapeles(carga: ByteArray): Pair<ByteArray, String> {
        val c = campos(carga)
        return sesion(c) to texto(c, 2, MAX_PORTAPAPELES)
    }

    /**
     * SessionRequest.access_proof (motor/PROTOCOLO.md, entrada 037): PBKDF2-HMAC-SHA256 de la
     * contraseña con la sal "kairos-remote/acceso/v1/<ID>", 100000 iteraciones y 32 bytes. Hecho a mano
     * con HmacSHA256 porque PBKDF2WithHmacSHA256 recién existe desde Android 8.
     */
    fun pruebaAcceso(clave: String, destino: Long): ByteArray {
        val bytesClave = clave.toByteArray(Charsets.UTF_8)
        require(bytesClave.isNotEmpty() && bytesClave.size <= 128 && codigoValido(destino))
        val mac = javax.crypto.Mac.getInstance("HmacSHA256")
        mac.init(javax.crypto.spec.SecretKeySpec(bytesClave, "HmacSHA256"))
        bytesClave.fill(0)
        mac.update("kairos-remote/acceso/v1/$destino".toByteArray(Charsets.US_ASCII))
        mac.update(byteArrayOf(0, 0, 0, 1))  // un solo bloque: 32 bytes de SHA-256
        var u = mac.doFinal()
        val t = u.copyOf()
        for (i in 2..100_000) {
            u = mac.doFinal(u)
            for (j in t.indices) t[j] = (t[j].toInt() xor u[j].toInt()).toByte()
        }
        return t
    }

    fun rechazo(sesion: ByteArray, motivo: Int) = codificar(1 to sesion, 2 to motivo)
    fun cierre(sesion: ByteArray, motivo: Int) = codificar(1 to sesion, 2 to motivo)

    fun leerWelcome(carga: ByteArray): Welcome {
        val c = campos(carga)
        val codigo = entero(c, 1)
        val ping = entero(c, 2)
        if (!codigoValido(codigo) || ping !in 5L..300L) throw ErrorProtocolo("welcome inválido")
        return Welcome(codigo, ping.toInt())
    }

    fun leerSolicitud(carga: ByteArray): Solicitud {
        val c = campos(carga, 6)
        val s = sesion(c)
        val destino = entero(c, 2)
        val permisos = entero(c, 3)
        if (!codigoValido(destino)) throw ErrorProtocolo("ID de destino inválido")
        if (permisos == 0L || permisos and PERM_TODOS.toLong().inv() != 0L) throw ErrorProtocolo("permisos inválidos")
        val prueba = bytes(c, 5)
        if (prueba.isNotEmpty() && prueba.size != TAM_PRUEBA) throw ErrorProtocolo("prueba de acceso inválida")
        return Solicitud(s, destino, permisos.toInt(), texto(c, 4, 64), prueba, entero(c, 6).toInt() and FEATURE_FLOW)
    }

    fun leerAceptacion(carga: ByteArray): Aceptacion {
        val c = campos(carga, 4)
        val s = sesion(c)
        val permisos = entero(c, 2)
        if (permisos == 0L || permisos and PERM_TODOS.toLong().inv() != 0L) throw ErrorProtocolo("permisos inválidos")
        val plataforma = entero(c, 3, Long.MAX_VALUE)
        return Aceptacion(s, permisos.toInt(), if (plataforma <= PLATAFORMA_ANDROID) plataforma.toInt() else PLATAFORMA_SIN_INDICAR,
            entero(c, 4).toInt() and FEATURE_FLOW)
    }

    fun leerRechazo(carga: ByteArray): Rechazo {
        val c = campos(carga)
        val s = sesion(c)
        val motivo = entero(c, 2)
        if (motivo > RECHAZO_CLAVE_INCORRECTA) throw ErrorProtocolo("motivo de rechazo desconocido")
        return Rechazo(s, motivo.toInt())
    }

    fun leerCierre(carga: ByteArray): Cierre {
        val c = campos(carga)
        val s = sesion(c)
        val motivo = entero(c, 2)
        if (motivo > CIERRE_ERROR) throw ErrorProtocolo("motivo de cierre desconocido")
        return Cierre(s, motivo.toInt())
    }

    fun leerVideo(carga: ByteArray): Video {
        val c = campos(carga)
        val s = sesion(c)
        val secuencia = entero(c, 2, Long.MAX_VALUE)
        val ancho = entero(c, 3)
        val alto = entero(c, 4)
        val datos = bytes(c, 6)
        if (ancho !in 1L..8192L || alto !in 1L..8192L || datos.isEmpty()) throw ErrorProtocolo("fotograma inválido")
        return Video(s, secuencia, ancho.toInt(), alto.toInt(), entero(c, 5, 1) == 1L, datos)
    }

    /** Recorta a [maximo] bytes de UTF-8 sin partir un carácter. */
    fun recortarUtf8(texto: String, maximo: Int): String {
        val crudo = texto.toByteArray(Charsets.UTF_8)
        if (crudo.size <= maximo) return texto
        var n = maximo
        while (n > 0 && (crudo[n].toInt() and 0xC0) == 0x80) n--
        return String(crudo, 0, n, Charsets.UTF_8)
    }
}
