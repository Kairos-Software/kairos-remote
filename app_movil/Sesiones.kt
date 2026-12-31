// Sesiones remotas en Android: como técnico (entrada 037) y como teléfono asistido (entrada 038).
//
// Un único cliente del relay para toda la app, vivo mientras alguna pantalla de Kairos Remote está
// a la vista (y un minuto más) o mientras corre ServicioRemoto. Las pantallas se enteran de los
// cambios con `escuchar` y el visor recibe el video con `destinoVideo`. Todo lo que toca la
// interfaz se ejecuta en el hilo principal.
//
// Asistido: una solicitud abre Compartir (o una notificación, si Android no deja abrir pantallas
// desde segundo plano). Con la contraseña correcta no se pregunta, pero Android igual pide
// confirmar la captura. ServicioRemoto obtiene la proyección y llama a `compartir`.
package ar.com.grupokairos.remote

import android.app.NotificationManager
import android.app.PendingIntent
import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.content.Intent
import android.media.projection.MediaProjection
import android.os.Build
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.os.Handler
import android.os.Looper
import android.widget.Toast
import java.io.IOException
import java.net.InetSocketAddress
import java.net.Socket
import java.security.KeyStore
import javax.crypto.KeyGenerator
import javax.crypto.Mac
import javax.net.ssl.HttpsURLConnection
import javax.net.ssl.SSLPeerUnverifiedException
import javax.net.ssl.SSLSocket
import javax.net.ssl.SSLSocketFactory

/**
 * Los 32 bytes del token del dispositivo: el panel los recibe en hexadecimal (Bearer) y el relay
 * tal cual (HELLO). Salen de una clave HMAC que nunca deja el almacén de claves de Android.
 */
@Synchronized fun tokenDispositivo(): ByteArray {
    val store = KeyStore.getInstance("AndroidKeyStore").apply { load(null) }
    val key = store.getKey("device", null) ?: KeyGenerator.getInstance("HmacSHA256", "AndroidKeyStore").run {
        init(KeyGenParameterSpec.Builder("device", KeyProperties.PURPOSE_SIGN).build()); generateKey()
    }
    return Mac.getInstance("HmacSHA256").run { init(key); doFinal("Kairos Remote v1".toByteArray()) }
}

object Sesiones : ClienteRelay.Oyente {
    const val HOST = "kairosremote.grupokairosarg.com"
    const val PUERTO = 8443
    private const val ESPERA_SIN_PANTALLAS_MS = 60_000L

    /** El relay solo acepta TLS 1.3, que Android trae desde la versión 10 (API 29). */
    val disponible get() = Build.VERSION.SDK_INT >= 29

    private val principal = Handler(Looper.getMainLooper())
    private var app: Context? = null
    @Volatile private var cliente: ClienteRelay? = null
    private var pantallas = 0
    private val oyentes = LinkedHashSet<() -> Unit>()
    private val apagar = Runnable { if (pantallas == 0) cliente?.run { terminar(); detener() } }

    /** Recibe cada fotograma de la sesión (desde el hilo de red). */
    private val inicioVideo = ArrayDeque<Protocolo.Video>()
    private var destinoVideo: ((Protocolo.Video) -> Unit)? = null
    @Volatile var cursor: Protocolo.Cursor? = null
        private set
    @Volatile var alMover: (() -> Unit)? = null

    @Synchronized fun recibirVideo(destino: ((Protocolo.Video) -> Unit)?) {
        destinoVideo = destino
        if (destino != null) while (inicioVideo.isNotEmpty()) destino(inicioVideo.removeFirst())
    }

    fun mostrado(sesion: ByteArray, numero: Long) { cliente?.mostrado(sesion, numero) }

    val conectado get() = cliente?.conectado == true
    val rol get() = cliente?.rol ?: ClienteRelay.Rol.NINGUNO
    val solicitudes get() = cliente?.solicitudes ?: 0L

    fun siLibre(inicio: Long, accion: () -> Unit): Boolean {
        cliente?.let { return it.siLibre(inicio, accion) }
        if (inicio != 0L) return false
        accion()
        return true
    }
    val destino get() = cliente?.destino ?: 0L
    val permisos get() = cliente?.permisos ?: 0
    val controla get() = rol == ClienteRelay.Rol.VIENDO && permisos and Protocolo.PERM_CONTROL != 0
    val comparteTexto get() = rol == ClienteRelay.Rol.VIENDO && permisos and Protocolo.PERM_PORTAPAPELES != 0
    /** Último texto que llegó del otro equipo: no se devuelve como si fuera nuevo. */
    @Volatile private var recibido: String? = null

    // ---- Asistido ----
    /** Solicitud que espera respuesta en este teléfono. [conClave]: la contraseña coincidió. */
    class Pendiente(val tecnico: String, val pedidos: Int, val conClave: Boolean, val llegada: Long)
    @Volatile var pendiente: Pendiente? = null
        private set
    val tecnico get() = cliente?.tecnico ?: ""
    val asistido get() = rol == ClienteRelay.Rol.ASISTIDO
    private val intentos = Acceso.Intentos()
    private val traductor = Traductor()
    @Volatile private var transmision: Transmision? = null

    /** Se llama cuando el panel confirmó el alta: el relay solo acepta equipos registrados. */
    fun arrancar(contexto: Context, token: ByteArray, version: String) {
        app = contexto.applicationContext
        if (!disponible) { token.fill(0); return }
        val c = cliente ?: ClienteRelay(::abrirTls, token, version, this).also { cliente = it }
        token.fill(0)
        if (pantallas > 0) c.iniciar()
    }

    fun usar() {
        pantallas++
        principal.removeCallbacks(apagar)
        cliente?.iniciar()
    }

    fun soltar() {
        pantallas = maxOf(0, pantallas - 1)
        if (pantallas == 0) principal.postDelayed(apagar, ESPERA_SIN_PANTALLAS_MS)
    }

    fun escuchar(oyente: () -> Unit) { oyentes += oyente }
    fun dejar(oyente: () -> Unit) { oyentes -= oyente }

    /**
     * Con [clave], la prueba se calcula en otro hilo (100000 iteraciones de PBKDF2) y [alTerminar]
     * recibe en el hilo principal si se pudo enviar la solicitud.
     */
    fun pedir(codigo: Long, clave: String, alTerminar: (Boolean) -> Unit) {
        val actual = cliente
        Thread {
            val prueba = if (clave.isEmpty()) ByteArray(0)
                else runCatching { Protocolo.pruebaAcceso(clave, codigo) }.getOrNull()
            val ok = prueba != null && actual === cliente && actual?.pedir(codigo, prueba) == true
            prueba?.fill(0)
            principal.post { alTerminar(ok); cambio() }
        }.start()
    }

    fun input(tipo: Int, x: Int = 0, y: Int = 0, boton: Int = 0, rueda: Int = 0, tecla: Int = 0, texto: String = "") =
        cliente?.enviarInput(tipo, x, y, boton, rueda, tecla, texto)

    fun enviarPortapapeles(texto: String): Boolean {
        recibido = texto
        return cliente?.enviarPortapapeles(texto) == true
    }
    /** Manda [texto] solo si es nuevo: ni lo último que llegó del otro equipo ni lo último enviado. */
    fun sincronizarPortapapeles(texto: String) {
        if (texto.isEmpty() || texto == recibido) return
        enviarPortapapeles(texto)
    }

    fun salir() {
        principal.removeCallbacks(apagar)
        cliente?.terminar()
        cliente?.detener()
        cliente = null
        synchronized(this) {
            inicioVideo.clear()
            destinoVideo = null
            cursor = null
        }
        pendiente = null
        dejarDeCompartir()
        cancelarAviso()
    }

    fun terminar() {
        cliente?.terminar()
        synchronized(this) { inicioVideo.clear(); cursor = null }
        pendiente = null
        principal.post { if (transmision != null) { dejarDeCompartir(); ServicioRemoto.instancia?.finCompartir() } }
        avisarCambio()
    }

    // ---- Asistido (entrada 038) ---------------------------------------------------------------

    fun rechazarPendiente(motivo: Int) {
        pendiente = null
        cliente?.rechazar(motivo)
        cancelarAviso()
        avisarCambio()
    }

    /**
     * Arranca la transmisión con la proyección que dio Android y acepta la solicitud. Devuelve un
     * texto de error (y rechaza) si no se pudo; null si la sesión empezó.
     */
    fun compartir(contexto: Context, proyeccion: MediaProjection, permisos: Int): String? {
        val c = cliente
        if (c == null || pendiente == null || c.rol != ClienteRelay.Rol.PREGUNTANDO) {
            runCatching { proyeccion.stop() }
            return "La solicitud venció o el técnico la canceló."
        }
        val prefs = Preferencias(contexto)
        val t = Transmision(contexto, proyeccion, Preferencias.CALIDADES[prefs.calidad], prefs.fps,
            cliente = c,
            alTerminar = { error ->
                principal.post {
                    if (transmision != null) {
                        transmision = null
                        cliente?.terminar()
                        aviso(error ?: "Se dejó de compartir la pantalla.")
                        ServicioRemoto.instancia?.finCompartir()
                    }
                }
            })
        try {
            t.iniciar()
        } catch (e: Exception) {
            t.detener()
            rechazarPendiente(Protocolo.RECHAZO_RECHAZADA)
            return "Este teléfono no pudo iniciar el video VP8 para compartir la pantalla."
        }
        traductor.reiniciar()
        pendiente = null
        if (!c.aceptar(permisos)) {
            t.detener()
            avisarCambio()
            return "La solicitud venció o el técnico la canceló."
        }
        transmision = t
        t.aceptada()
        if (permisos and Protocolo.PERM_CONTROL != 0) Complemento.conectar(contexto)
        avisarCambio()
        return null
    }

    /** Detiene la captura (sin avisar al técnico: para eso, terminar). Hilo principal. */
    fun dejarDeCompartir() {
        val t = transmision ?: return
        transmision = null
        t.detener()
        app?.let { Complemento.desconectar(it) }
        traductor.reiniciar()
    }

    override fun solicitud(s: Protocolo.Solicitud) {
        val a = app ?: return cliente?.rechazar(Protocolo.RECHAZO_BLOQUEADO) ?: Unit
        val prefs = Preferencias(a)
        when {
            !prefs.aceptarSolicitudes -> { cliente?.rechazar(Protocolo.RECHAZO_BLOQUEADO); return }
            s.prueba.isEmpty() -> preguntar(a, s, false)
            else -> Thread {
                // 100000 iteraciones de PBKDF2: fuera del hilo de red, que tiene que seguir leyendo.
                val bien = !intentos.bloqueado() && prefs.clave()?.let { clave ->
                    val esperada = runCatching { Protocolo.pruebaAcceso(clave, cliente?.codigo ?: 0L) }.getOrNull()
                    (esperada != null && Acceso.iguales(esperada, s.prueba)).also { esperada?.fill(0) }
                } == true
                if (bien) { intentos.acierto(); preguntar(a, s, true) }
                else {
                    if (!intentos.bloqueado()) intentos.fallo()
                    cliente?.rechazar(Protocolo.RECHAZO_CLAVE_INCORRECTA)
                }
            }.start()
        }
    }

    private fun preguntar(a: Context, s: Protocolo.Solicitud, conClave: Boolean) {
        pendiente = Pendiente(s.tecnico, s.permisos, conClave, System.currentTimeMillis())
        principal.post {
            if (cliente?.rol != ClienteRelay.Rol.PREGUNTANDO || pendiente == null) return@post
            val abrir = Intent(a, Compartir::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_CLEAR_TOP)
            // Android 10+ solo deja abrir pantallas desde segundo plano en algunos casos (por ejemplo,
            // con el servicio de accesibilidad activo): por las dudas, también va una notificación.
            runCatching { a.startActivity(abrir) }
            runCatching {
                val pi = PendingIntent.getActivity(a, 2, abrir, PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
                ServicioRemoto.canales(a)
                val n = ServicioRemoto.constructor(a, ServicioRemoto.CANAL_SOLICITUDES)
                    .setSmallIcon(R.drawable.icon)
                    .setContentTitle("Solicitud de asistencia")
                    .setContentText("${s.tecnico.ifEmpty { "Un técnico" }} quiere conectarse. Tocá para responder.")
                    .setContentIntent(pi)
                    .setFullScreenIntent(pi, true)
                    .setAutoCancel(true)
                    .setTimeoutAfter(Compartir.ESPERA_MS)
                    .setCategory(android.app.Notification.CATEGORY_CALL)
                    .build()
                a.getSystemService(NotificationManager::class.java).notify(ServicioRemoto.ID_SOLICITUD, n)
            }
            cambio()
        }
    }

    private fun cancelarAviso() {
        principal.post { runCatching { app?.getSystemService(NotificationManager::class.java)?.cancel(ServicioRemoto.ID_SOLICITUD) } }
    }

    override fun entrada(e: Protocolo.Entrada) {
        val accion = traductor.procesar(e) ?: return
        Complemento.enviar(accion)
    }

    // ---- Eventos del cliente (hilo de red) ----------------------------------------------------

    override fun estado(conectado: Boolean) = avisarCambio()

    // La pantalla principal abre el visor al enterarse (o cuando vuelve a la vista, si estaba oculta:
    // Android no deja abrir pantallas desde segundo plano).
    @Synchronized override fun aceptada(permisos: Int) {
        inicioVideo.clear()
        cursor = null
        avisarCambio()
    }

    override fun rechazada(motivo: Int) = aviso(ClienteRelay.textoRechazo(motivo))

    override fun acuse(secuencia: Long) { transmision?.acuse(secuencia) }

    override fun cursor(c: Protocolo.Cursor) {
        cursor = c
        alMover?.invoke()
    }

    @Synchronized override fun video(v: Protocolo.Video) {
        val destino = destinoVideo
        if (destino != null) { destino(v); return }
        // SESSION_ACCEPT puede llegar en la misma lectura que la primera clave, antes de la Surface.
        if (v.clave || inicioVideo.size >= 8) inicioVideo.clear()
        if (v.clave || inicioVideo.isNotEmpty()) inicioVideo.addLast(v)
    }

    override fun portapapeles(texto: String) {
        principal.post {
            if (texto == recibido || texto.isEmpty()) return@post
            recibido = texto
            val a = app ?: return@post
            runCatching {
                a.getSystemService(ClipboardManager::class.java).setPrimaryClip(ClipData.newPlainText("Kairos Remote", texto))
                Toast.makeText(a, "Se copió el portapapeles del otro equipo.", Toast.LENGTH_SHORT).show()
            }
        }
    }

    override fun cerrada(motivo: Int, porCorte: Boolean) {
        synchronized(this) { inicioVideo.clear(); cursor = null }
        val preguntando = pendiente != null
        pendiente = null
        cancelarAviso()
        principal.post {
            if (transmision != null) { dejarDeCompartir(); ServicioRemoto.instancia?.finCompartir() }
        }
        if (preguntando) { avisarCambio(); return }  // venció o la cancelaron: Compartir se cierra sola
        aviso(when {
            porCorte -> "Se cortó la conexión: la sesión terminó."
            motivo == Protocolo.CIERRE_ERROR -> "Se cortó la conexión con el otro equipo."
            else -> "El otro equipo terminó la sesión."
        })
    }

    private fun aviso(texto: String) {
        principal.post {
            app?.let { Toast.makeText(it, texto, Toast.LENGTH_LONG).show() }
            cambio()
        }
    }

    private fun avisarCambio() { principal.post { cambio() } }
    private fun cambio() { oyentes.toList().forEach { it() } }

    // ---- TLS 1.3 con la cadena y el nombre del servidor verificados ---------------------------

    private fun abrirTls(): Socket {
        val plano = Socket()
        try {
            plano.connect(InetSocketAddress(HOST, PUERTO), 10_000)
            plano.soTimeout = 15_000
            val s = (SSLSocketFactory.getDefault() as SSLSocketFactory).createSocket(plano, HOST, PUERTO, true) as SSLSocket
            s.enabledProtocols = arrayOf("TLSv1.3")
            s.sslParameters = s.sslParameters.apply { endpointIdentificationAlgorithm = "HTTPS" }
            s.startHandshake()
            // Además del chequeo de arriba, el mismo verificador que usa HTTPS: nunca se envía el token
            // a un servidor cuyo certificado no sea de HOST.
            if (!HttpsURLConnection.getDefaultHostnameVerifier().verify(HOST, s.session)) {
                s.close()
                throw SSLPeerUnverifiedException("el certificado no es de $HOST")
            }
            return s
        } catch (e: IOException) {
            runCatching { plano.close() }
            throw e
        }
    }
}
