// Conexión permanente con el relay de sesiones (relay/servidor.py), como técnico y como asistido.
//
// Igual que la app de Windows (app_windows/src/sesion.cpp): se presenta con HELLO, recibe WELCOME,
// mantiene la conexión con PING y se reconecta sola.
// - Técnico: pide la sesión por ID (SESSION_REQUEST), espera SESSION_ACCEPT o SESSION_REJECT y
//   recibe VIDEO hasta el CLOSE.
// - Asistido (entrada 038): recibe SESSION_REQUEST, la app decide (aceptar o rechazar), envía
//   VIDEO y recibe INPUT. Mientras hay una sesión o una pregunta abierta, otra solicitud recibe
//   «ocupado».
//
// No usa nada de Android: la conexión TLS la arma quien crea el cliente (función `abrir`), y así
// también se prueba en la PC contra el relay real (app_movil/pruebas).
package ar.com.grupokairos.remote

import java.io.IOException
import java.io.InputStream
import java.net.Socket
import java.net.SocketTimeoutException
import java.security.SecureRandom
import java.util.concurrent.LinkedBlockingQueue

class ClienteRelay(
    private val abrir: () -> Socket,
    token: ByteArray,
    private val versionApp: String,
    private val oyente: Oyente,
) {
    interface Oyente {
        /** Conectado = el relay aceptó el HELLO. */
        fun estado(conectado: Boolean) {}
        fun aceptada(permisos: Int) {}
        fun rechazada(motivo: Int) {}
        fun video(v: Protocolo.Video) {}
        fun acuse(secuencia: Long) {}
        fun cursor(c: Protocolo.Cursor) {}
        /** La sesión o la solicitud terminó del otro lado (o se cortó la conexión). */
        fun cerrada(motivo: Int, porCorte: Boolean) {}
        /** Texto del portapapeles del otro equipo (solo con el permiso de portapapeles). */
        fun portapapeles(texto: String) {}
        /** Alguien pide asistir a este equipo: responder con aceptar o rechazar. */
        fun solicitud(s: Protocolo.Solicitud) {}
        /** Evento de mouse o teclado del técnico (solo asistido y con control concedido). */
        fun entrada(e: Protocolo.Entrada) {}
    }

    /** PREGUNTANDO: llegó una solicitud y la app todavía no respondió. ASISTIDO: compartiendo. */
    enum class Rol { NINGUNO, PIDIENDO, VIENDO, PREGUNTANDO, ASISTIDO }

    private val token = token.copyOf()
    private val azar = SecureRandom()
    private val candado = Object()
    @Volatile private var activo = false
    @Volatile private var hilo: Thread? = null
    private var socket: Socket? = null
    private var cola: LinkedBlockingQueue<ByteArray>? = null
    private var sesion = ByteArray(Protocolo.TAM_SESION)

    @Volatile var conectado = false
        private set
    @Volatile var codigo = 0L
        private set
    @Volatile var solicitudes = 0L
        private set
    @Volatile var rol = Rol.NINGUNO
        private set(value) {
            if (field == Rol.NINGUNO && value != Rol.NINGUNO) solicitudes++
            field = value
        }

    /** Evita que entre una solicitud entre la última comprobación y el commit del instalador. */
    fun siLibre(inicio: Long, accion: () -> Unit): Boolean = synchronized(candado) {
        if (!Instalacion.permitida(rol, inicio, solicitudes)) return false
        accion()
        true
    }

    @Volatile var destino = 0L
        private set
    /** Permisos concedidos en la sesión en curso (por el otro equipo, o por este si es el asistido). */
    @Volatile var permisos = 0
        private set
    /** Asistido: «ID · nombre» del técnico, verificado por el relay, y los permisos que pidió. */
    @Volatile var tecnico = ""
        private set
    @Volatile var pedidos = 0
        private set
    @Volatile var flujo = false
        private set
    private var confirmado = -1L
    private var secuencia = 0L
    // Fotogramas que esperan salir: con la red lenta no se acumulan (se pide un cuadro clave).
    private val videosEnCola = java.util.concurrent.ConcurrentHashMap.newKeySet<ByteArray>()

    init {
        require(token.size == Protocolo.TAM_TOKEN)
    }

    fun iniciar() {
        synchronized(candado) {
            if (activo) return
            activo = true
            hilo = Thread({ bucle() }, "kairos-relay").apply { isDaemon = true; start() }
        }
    }

    fun detener() {
        val h: Thread?
        val r: Rol
        val estaba: Boolean
        synchronized(candado) {
            if (!activo) return
            activo = false
            h = hilo
            hilo = null
            runCatching { socket?.close() }
            socket = null
            cola?.put(FIN)
            cola = null
            r = rol
            rol = Rol.NINGUNO
            estaba = conectado
            conectado = false
            candado.notifyAll()
        }
        h?.interrupt()
        if (estaba) oyente.estado(false)
        if (r != Rol.NINGUNO) oyente.cerrada(Protocolo.CIERRE_ERROR, true)
    }

    /**
     * false si no hay conexión con el relay, ya hay una sesión o el ID es inválido. Con [prueba]
     * (Protocolo.pruebaAcceso) el otro equipo acepta solo si coincide con su contraseña de acceso.
     */
    fun pedir(codigoDestino: Long, prueba: ByteArray = ByteArray(0)): Boolean {
        synchronized(candado) {
            val c = cola
            if (!conectado || c == null || rol != Rol.NINGUNO || !Protocolo.codigoValido(codigoDestino) ||
                codigoDestino == codigo) return false
            val s = ByteArray(Protocolo.TAM_SESION)
            do azar.nextBytes(s) while (s.all { it.toInt() == 0 })
            sesion = s
            destino = codigoDestino
            permisos = 0
            flujo = false
            rol = Rol.PIDIENDO
            c.put(Protocolo.trama(Protocolo.SESSION_REQUEST,
                Protocolo.solicitud(s, codigoDestino, Protocolo.PERM_PEDIDOS, prueba, Protocolo.FEATURE_FLOW)))
            return true
        }
    }

    /** Se llama desde la superficie del visor, solo para imágenes efectivamente presentadas. */
    fun mostrado(id: ByteArray, numero: Long) {
        synchronized(candado) {
            if (!flujo || rol != Rol.VIENDO || !esMia(id) || numero <= confirmado) return
            cola?.put(Protocolo.trama(Protocolo.VIDEO_ACK, Protocolo.videoAck(id, numero)))
            confirmado = numero
        }
    }

    /** Evento de mouse o teclado. Se descarta si no hay sesión con permiso de control. */
    fun enviarInput(tipo: Int, x: Int = 0, y: Int = 0, boton: Int = 0, rueda: Int = 0, tecla: Int = 0, texto: String = "") {
        synchronized(candado) {
            if (rol != Rol.VIENDO || permisos and Protocolo.PERM_CONTROL == 0) return
            cola?.put(Protocolo.trama(Protocolo.INPUT, Protocolo.input(sesion, tipo, x.coerceIn(0, 65535),
                y.coerceIn(0, 65535), boton, rueda.coerceIn(-1200, 1200), tecla, texto)))
        }
    }

    /** Copia [texto] al portapapeles del otro equipo. false si no hay permiso de portapapeles. */
    fun enviarPortapapeles(texto: String): Boolean {
        synchronized(candado) {
            if ((rol != Rol.VIENDO && rol != Rol.ASISTIDO) || permisos and Protocolo.PERM_PORTAPAPELES == 0) return false
            cola?.put(Protocolo.trama(Protocolo.CLIPBOARD, Protocolo.portapapeles(sesion, texto))) ?: return false
            return true
        }
    }

    /** Cancela la solicitud, rechaza la pregunta abierta o termina la sesión (CLOSE con motivo usuario). */
    fun terminar() {
        synchronized(candado) {
            when (rol) {
                Rol.NINGUNO -> return
                Rol.PREGUNTANDO -> cola?.put(Protocolo.trama(Protocolo.SESSION_REJECT,
                    Protocolo.rechazo(sesion, Protocolo.RECHAZO_RECHAZADA)))
                else -> cola?.put(Protocolo.trama(Protocolo.CLOSE, Protocolo.cierre(sesion, Protocolo.CIERRE_USUARIO)))
            }
            rol = Rol.NINGUNO
        }
    }

    // ---- Asistido (entrada 038) -----------------------------------------------------------

    /**
     * Acepta la solicitud abierta con [concedidos] ∩ lo pedido (tiene que incluir ver). false si ya no
     * hay solicitud (venció o el técnico canceló).
     */
    fun aceptar(concedidos: Int): Boolean {
        synchronized(candado) {
            val p = concedidos and pedidos
            val c = cola
            if (rol != Rol.PREGUNTANDO || c == null || p and Protocolo.PERM_VER == 0) return false
            c.put(Protocolo.trama(Protocolo.SESSION_ACCEPT, Protocolo.aceptacion(sesion, p,
                funciones = if (flujo) Protocolo.FEATURE_FLOW else 0)))
            // Una pantalla táctil no tiene puntero global. Ocultar cualquier forma anterior del visor.
            if (flujo) c.put(Protocolo.trama(Protocolo.CURSOR, Protocolo.cursor(sesion, 0, 0, 0, false)))
            rol = Rol.ASISTIDO
            permisos = p
            secuencia = 0
            return true
        }
    }

    fun rechazar(motivo: Int) {
        synchronized(candado) {
            if (rol != Rol.PREGUNTANDO) return
            cola?.put(Protocolo.trama(Protocolo.SESSION_REJECT, Protocolo.rechazo(sesion, motivo)))
            rol = Rol.NINGUNO
        }
    }

    /**
     * Fotograma VP8 de la pantalla. false si no se envió: sin sesión, o con la red atrasada y un
     * fotograma que no es clave (entonces quien codifica tiene que pedir un cuadro clave).
     */
    fun enviarVideo(ancho: Int, alto: Int, clave: Boolean, datos: ByteArray,
                    alEnviar: (Long) -> Unit = {}): Boolean {
        synchronized(candado) {
            val c = cola
            if (rol != Rol.ASISTIDO || c == null) return false
            if (!flujo && !clave && videosEnCola.size >= MAX_VIDEOS_EN_COLA) return false
            if (flujo && videosEnCola.size >= 8) return false
            val t = Protocolo.trama(Protocolo.VIDEO, Protocolo.video(sesion, ++secuencia, ancho, alto, clave, datos))
            alEnviar(secuencia)
            videosEnCola += t
            c.put(t)
            return true
        }
    }

    // ---- Hilo de red ----------------------------------------------------------------------

    // Un hilo detenido puede tardar en salir: si mientras tanto se inició otro, el viejo ya no toca nada.
    private fun vigente() = hilo === Thread.currentThread()

    private fun bucle() {
        var espera = 2000L
        while (vigente()) {
            val bienvenido = try { conexion() } catch (e: Exception) { false }
            if (!vigente()) break
            cortado()
            espera = if (bienvenido) 2000L else minOf(espera * 2, 30_000L)
            try {
                synchronized(candado) { if (vigente()) candado.wait(espera) }
            } catch (e: InterruptedException) {
                break
            }
        }
    }

    private fun cortado() {
        val r: Rol
        val estaba: Boolean
        synchronized(candado) {
            runCatching { socket?.close() }
            socket = null
            cola?.put(FIN)
            cola = null
            r = rol
            rol = Rol.NINGUNO
            estaba = conectado
            conectado = false
        }
        if (estaba) oyente.estado(false)
        if (r != Rol.NINGUNO) oyente.cerrada(Protocolo.CIERRE_ERROR, true)
    }

    /** Una conexión completa. true si llegó a recibir WELCOME. */
    private fun conexion(): Boolean {
        val s = abrir()
        val salida = LinkedBlockingQueue<ByteArray>()
        synchronized(candado) {
            if (!vigente()) { s.close(); return false }
            socket = s
            cola = salida
            videosEnCola.clear()
        }
        s.soTimeout = 1000
        s.tcpNoDelay = true
        val escritor = Thread({
            try {
                val out = s.getOutputStream()
                while (true) {
                    val t = salida.take()
                    if (t === FIN) break
                    out.write(t)
                    out.flush()
                    videosEnCola -= t
                }
            } catch (e: Exception) {
                runCatching { s.close() }
            }
        }, "kairos-relay-tx").apply { isDaemon = true; start() }

        salida.put(Protocolo.trama(Protocolo.HELLO, Protocolo.hello(token, versionApp)))
        val entrada: InputStream = s.getInputStream()
        val lector = Protocolo.Lector()
        val buf = ByteArray(65536)
        val inicio = System.currentTimeMillis()
        var ultimoRx = inicio
        var ultimoPing = inicio
        var ping = 20
        var bienvenido = false
        try {
            while (vigente()) {
                val n = try { entrada.read(buf) } catch (e: SocketTimeoutException) { 0 }
                if (n < 0) break
                val ahora = System.currentTimeMillis()
                if (n > 0) {
                    ultimoRx = ahora
                    lector.agregar(buf, 0, n)
                    while (true) {
                        val (tipo, carga) = lector.siguiente() ?: break
                        if (tipo == Protocolo.WELCOME) {
                            if (bienvenido) throw ErrorProtocolo("WELCOME repetido")
                            val w = Protocolo.leerWelcome(carga)
                            bienvenido = true
                            ping = w.ping
                            codigo = w.codigo
                            conectado = true
                            oyente.estado(true)
                        } else {
                            if (!bienvenido) throw ErrorProtocolo("mensaje antes de WELCOME")
                            procesar(tipo, carga, salida)
                        }
                    }
                }
                if (!bienvenido && ahora - inicio > ESPERA_WELCOME_MS) break  // token rechazado
                if (bienvenido && ahora - ultimoPing >= ping * 1000L) {
                    salida.put(Protocolo.trama(Protocolo.PING))
                    ultimoPing = ahora
                }
                if (bienvenido && ahora - ultimoRx > ping * 3000L) break  // relay mudo
            }
        } catch (e: ErrorProtocolo) {
            // El relay mandó algo inválido: se corta y se reconecta.
        } catch (e: IOException) {
        } finally {
            salida.put(FIN)
            runCatching { s.close() }
            escritor.join(1000)
            buf.fill(0)
        }
        return bienvenido
    }

    private fun esMia(s: ByteArray) = s.contentEquals(sesion)

    private fun procesar(tipo: Int, carga: ByteArray, salida: LinkedBlockingQueue<ByteArray>) {
        when (tipo) {
            Protocolo.PING -> if (carga.isNotEmpty()) throw ErrorProtocolo("PING con carga")
            Protocolo.SESSION_REQUEST -> {
                val m = Protocolo.leerSolicitud(carga)
                val libre = synchronized(candado) {
                    (rol == Rol.NINGUNO).also { ok ->
                        if (ok) {
                            rol = Rol.PREGUNTANDO
                            sesion = m.sesion
                            tecnico = m.tecnico
                            pedidos = m.permisos
                            flujo = m.funciones != 0
                            permisos = 0
                        }
                    }
                }
                if (libre) oyente.solicitud(m)
                else salida.put(Protocolo.trama(Protocolo.SESSION_REJECT, Protocolo.rechazo(m.sesion, Protocolo.RECHAZO_OCUPADO)))
            }
            Protocolo.SESSION_ACCEPT -> {
                val m = Protocolo.leerAceptacion(carga)
                val ver = m.permisos and Protocolo.PERM_VER != 0
                val ok = synchronized(candado) {
                    (rol == Rol.PIDIENDO && esMia(m.sesion)).also { mia ->
                        if (mia) {
                            flujo = m.funciones != 0
                            confirmado = -1
                            rol = if (ver) Rol.VIENDO else Rol.NINGUNO
                            permisos = m.permisos
                        }
                    }
                }
                if (ok) {
                    if (ver) oyente.aceptada(m.permisos)
                    else {  // aceptó sin el permiso de ver: no sirve, se cierra
                        salida.put(Protocolo.trama(Protocolo.CLOSE, Protocolo.cierre(m.sesion, Protocolo.CIERRE_USUARIO)))
                        oyente.cerrada(Protocolo.CIERRE_SIN_MOTIVO, false)
                    }
                }
            }
            Protocolo.SESSION_REJECT -> {
                val m = Protocolo.leerRechazo(carga)
                val ok = synchronized(candado) {
                    (rol == Rol.PIDIENDO && esMia(m.sesion)).also { if (it) rol = Rol.NINGUNO }
                }
                if (ok) oyente.rechazada(m.motivo)
            }
            Protocolo.VIDEO -> {
                val m = Protocolo.leerVideo(carga)
                if (rol == Rol.VIENDO && esMia(m.sesion)) oyente.video(m)
            }
            Protocolo.VIDEO_ACK -> {
                val (id, numero) = Protocolo.leerVideoAck(carga)
                if (flujo && rol == Rol.ASISTIDO && esMia(id)) oyente.acuse(numero)
            }
            Protocolo.CURSOR -> {
                val m = Protocolo.leerCursor(carga)
                if (flujo && rol == Rol.VIENDO && esMia(m.sesion)) oyente.cursor(m)
            }
            Protocolo.INPUT -> {
                val e = Protocolo.leerInput(carga)
                if (rol == Rol.ASISTIDO && esMia(e.sesion) && permisos and Protocolo.PERM_CONTROL != 0) oyente.entrada(e)
            }
            Protocolo.CLIPBOARD -> {
                val (s, texto) = Protocolo.leerPortapapeles(carga)
                if ((rol == Rol.VIENDO || rol == Rol.ASISTIDO) && esMia(s) && permisos and Protocolo.PERM_PORTAPAPELES != 0)
                    oyente.portapapeles(texto)
            }
            Protocolo.CLOSE -> {
                val m = Protocolo.leerCierre(carga)
                val ok = synchronized(candado) {
                    (rol != Rol.NINGUNO && esMia(m.sesion)).also { if (it) rol = Rol.NINGUNO }
                }
                if (ok) oyente.cerrada(m.motivo, false)
            }
            else -> throw ErrorProtocolo("trama inesperada")  // HELLO o WELCOME fuera de lugar
        }
    }

    companion object {
        private val FIN = ByteArray(0)
        private const val MAX_VIDEOS_EN_COLA = 2
        private const val ESPERA_WELCOME_MS = 15_000L

        fun textoRechazo(motivo: Int) = when (motivo) {
            Protocolo.RECHAZO_RECHAZADA -> "El equipo rechazó la solicitud."
            Protocolo.RECHAZO_SIN_RESPUESTA -> "El equipo no respondió a tiempo."
            Protocolo.RECHAZO_OCUPADO -> "El equipo está en otra sesión. Probá más tarde."
            Protocolo.RECHAZO_BLOQUEADO -> "El equipo no acepta solicitudes en este momento."
            Protocolo.RECHAZO_NO_CONECTADO -> "El equipo no está conectado o el ID no existe."
            Protocolo.RECHAZO_CLAVE_INCORRECTA -> "Contraseña incorrecta o bloqueada por intentos fallidos."
            else -> "No se pudo iniciar la sesión."
        }
    }
}
