// Sesiones remotas en Android (entrada 037): por ahora solo como técnico («ver desde el celular»).
//
// Un único cliente del relay para toda la app, vivo mientras alguna pantalla de Kairos Remote está
// a la vista (y un minuto más). Las pantallas se enteran de los cambios con `escuchar` y el visor
// recibe el video con `destinoVideo`. Todo lo que toca la interfaz se ejecuta en el hilo principal.
package ar.com.grupokairos.remote

import android.content.ClipData
import android.content.ClipboardManager
import android.content.Context
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.widget.Toast
import java.io.IOException
import java.net.InetSocketAddress
import java.net.Socket
import javax.net.ssl.HttpsURLConnection
import javax.net.ssl.SSLPeerUnverifiedException
import javax.net.ssl.SSLSocket
import javax.net.ssl.SSLSocketFactory

object Sesiones : ClienteRelay.Oyente {
    const val HOST = "kairosremote.grupokairosarg.com"
    const val PUERTO = 8443
    private const val ESPERA_SIN_PANTALLAS_MS = 60_000L

    /** El relay solo acepta TLS 1.3, que Android trae desde la versión 10 (API 29). */
    val disponible get() = Build.VERSION.SDK_INT >= 29

    private val principal = Handler(Looper.getMainLooper())
    private var app: Context? = null
    private var cliente: ClienteRelay? = null
    private var pantallas = 0
    private val oyentes = LinkedHashSet<() -> Unit>()
    private val apagar = Runnable { if (pantallas == 0) cliente?.run { terminar(); detener() } }

    /** Recibe cada fotograma de la sesión (desde el hilo de red). */
    @Volatile var destinoVideo: ((Protocolo.Video) -> Unit)? = null

    val conectado get() = cliente?.conectado == true
    val rol get() = cliente?.rol ?: ClienteRelay.Rol.NINGUNO
    val destino get() = cliente?.destino ?: 0L
    val permisos get() = cliente?.permisos ?: 0
    val controla get() = rol == ClienteRelay.Rol.VIENDO && permisos and Protocolo.PERM_CONTROL != 0
    val comparteTexto get() = rol == ClienteRelay.Rol.VIENDO && permisos and Protocolo.PERM_PORTAPAPELES != 0
    /** Último texto que llegó del otro equipo: no se devuelve como si fuera nuevo. */
    @Volatile private var recibido: String? = null

    /** Se llama cuando el panel confirmó el alta: el relay solo acepta equipos registrados. */
    fun arrancar(contexto: Context, token: ByteArray, version: String) {
        app = contexto.applicationContext
        if (!disponible) return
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
        Thread {
            val prueba = if (clave.isEmpty()) ByteArray(0)
                else runCatching { Protocolo.pruebaAcceso(clave, codigo) }.getOrNull()
            val ok = prueba != null && cliente?.pedir(codigo, prueba) == true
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
    fun terminar() { cliente?.terminar(); avisarCambio() }

    // ---- Eventos del cliente (hilo de red) ----------------------------------------------------

    override fun estado(conectado: Boolean) = avisarCambio()

    // La pantalla principal abre el visor al enterarse (o cuando vuelve a la vista, si estaba oculta:
    // Android no deja abrir pantallas desde segundo plano).
    override fun aceptada(permisos: Int) = avisarCambio()

    override fun rechazada(motivo: Int) = aviso(ClienteRelay.textoRechazo(motivo))

    override fun video(v: Protocolo.Video) { destinoVideo?.invoke(v) }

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

    override fun cerrada(motivo: Int, porCorte: Boolean) = aviso(when {
        porCorte -> "Se cortó la conexión: la sesión terminó."
        motivo == Protocolo.CIERRE_ERROR -> "Se cortó la conexión con el otro equipo."
        else -> "El otro equipo terminó la sesión."
    })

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
