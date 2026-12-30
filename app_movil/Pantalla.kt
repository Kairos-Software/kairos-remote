// Transmisión de la pantalla del teléfono (entrada 038): MediaProjection dibuja la pantalla en la
// superficie de entrada de un codificador VP8 de MediaCodec, y cada fotograma codificado sale por
// el relay (ClienteRelay.enviarVideo). El VP8 es el mismo que decodifica la app de Windows (libvpx).
//
// Con flujo se frena la salida sin romper la cadena de referencias VP8. Sin flujo se
// conserva el descarte hasta la próxima clave. Al girar el teléfono se vuelve a
// crear el codificador con el nuevo tamaño y se arranca con un cuadro clave.
package ar.com.grupokairos.remote

import android.content.Context
import android.hardware.display.DisplayManager
import android.hardware.display.VirtualDisplay
import android.media.MediaCodec
import android.media.MediaCodecInfo
import android.media.MediaFormat
import android.media.projection.MediaProjection
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.HandlerThread
import android.util.DisplayMetrics
import android.view.Display
import android.view.Surface

class Transmision(
    contexto: Context,
    private val proyeccion: MediaProjection,
    private val calidad: Preferencias.Calidad,
    private val fps: Int,
    private val cliente: ClienteRelay,
    /** La captura terminó sola (Android la detuvo, o falló el codificador). */
    private val alTerminar: (String?) -> Unit,
) {
    private val pantallas = contexto.getSystemService(DisplayManager::class.java)
    private val densidad = contexto.resources.displayMetrics.densityDpi
    private val hilo = HandlerThread("kairos-pantalla").apply { start() }
    private val manejador = Handler(hilo.looper)
    private var virtual: VirtualDisplay? = null
    @Volatile private var codificador: MediaCodec? = null
    private var superficie: Surface? = null
    private var salida: Thread? = null
    @Volatile private var activa = false
    @Volatile private var esperandoClave = true
    private fun ahora() = android.os.SystemClock.elapsedRealtime()
    private val flujo = if (cliente.flujo) ControlTasa(calidad.kbps, ahora()) else null
    fun acuse(numero: Long) { flujo?.acuse(numero, ahora()) }

    private var ancho = 0
    private var alto = 0

    private val alGirar = object : DisplayManager.DisplayListener {
        override fun onDisplayAdded(id: Int) {}
        override fun onDisplayRemoved(id: Int) {}
        override fun onDisplayChanged(id: Int) {
            if (id == Display.DEFAULT_DISPLAY && activa) {
                val (w, h) = medida()
                if (w != ancho || h != alto) reconfigurar(w, h)
            }
        }
    }

    private val alDetener = object : MediaProjection.Callback() {
        override fun onStop() { if (activa) { detener(); alTerminar(null) } }
    }

    /** Lanza la excepción del codificador si el teléfono no tiene VP8 (se avisa al técnico). */
    fun iniciar() {
        activa = true
        proyeccion.registerCallback(alDetener, manejador)  // obligatorio desde Android 14
        val (w, h0) = medida()
        ancho = w
        alto = h0
        crearCodificador(w, h0)
        virtual = proyeccion.createVirtualDisplay("Kairos Remote", w, h0, densidad,
            DisplayManager.VIRTUAL_DISPLAY_FLAG_AUTO_MIRROR, superficie, null, manejador)
    }

    // No consumir el primer cuadro antes de que salga SESSION_ACCEPT.
    fun aceptada() {
        codificador?.let { arrancarSalida(it, ancho, alto) }
        pantallas.registerDisplayListener(alGirar, manejador)
    }

    private fun pedirClave() {
        esperandoClave = true
        runCatching { codificador?.setParameters(Bundle().apply { putInt(MediaCodec.PARAMETER_KEY_REQUEST_SYNC_FRAME, 0) }) }
    }

    fun detener() {
        if (!activa) return
        activa = false
        runCatching { pantallas.unregisterDisplayListener(alGirar) }
        runCatching { proyeccion.unregisterCallback(alDetener) }
        cerrarCodificador()
        runCatching { virtual?.release() }
        virtual = null
        runCatching { proyeccion.stop() }
        hilo.quitSafely()
    }

    // Tamaño de la pantalla completa, escalado para que el lado mayor no pase la calidad elegida.
    // Múltiplos de 16: algunos codificadores no aceptan otros tamaños.
    private fun medida(): Pair<Int, Int> {
        val m = DisplayMetrics()
        @Suppress("DEPRECATION")
        pantallas.getDisplay(Display.DEFAULT_DISPLAY).getRealMetrics(m)
        return Escala.medida(m.widthPixels, m.heightPixels, calidad.ladoMayor)
    }

    private fun crearCodificador(w: Int, h: Int): MediaCodec {
        val f = MediaFormat.createVideoFormat(MIME, w, h).apply {
            setInteger(MediaFormat.KEY_COLOR_FORMAT, MediaCodecInfo.CodecCapabilities.COLOR_FormatSurface)
            setInteger(MediaFormat.KEY_BIT_RATE, calidad.kbps * 1000)
            setInteger(MediaFormat.KEY_FRAME_RATE, fps)
            setInteger(MediaFormat.KEY_I_FRAME_INTERVAL, if (flujo == null) 3 else -1)
            // Con la pantalla quieta igual sale un cuadro cada medio segundo (y así llegan los cuadros clave).
            setLong(MediaFormat.KEY_REPEAT_PREVIOUS_FRAME_AFTER, 500_000L)
            if (Build.VERSION.SDK_INT >= 29) setFloat(MediaFormat.KEY_MAX_FPS_TO_ENCODER, fps.toFloat())
            // Prioridad de tiempo real: el codificador no acumula cuadros para comprimir mejor.
            setInteger(MediaFormat.KEY_PRIORITY, 0)
            if (Build.VERSION.SDK_INT >= 30) setInteger(MediaFormat.KEY_LATENCY, 1)
        }
        val c = MediaCodec.createEncoderByType(MIME)
        try {
            c.configure(f, null, null, MediaCodec.CONFIGURE_FLAG_ENCODE)
            superficie = c.createInputSurface()
            c.start()
        } catch (e: Exception) {
            runCatching { c.release() }
            throw e
        }
        codificador = c
        esperandoClave = true
        return c
    }

    private fun arrancarSalida(c: MediaCodec, w: Int, h: Int) {
        salida = Thread({ leer(c, w, h) }, "kairos-vp8").apply { isDaemon = true; start() }
    }

    private fun leer(c: MediaCodec, w: Int, h: Int) {
        val info = MediaCodec.BufferInfo()
        var tasa = calidad.kbps
        var suspendido = false
        try {
            while (activa && codificador === c) {
                if (flujo != null) {
                    val t = ahora()
                    val paso = flujo.paso(t)
                    val nueva = flujo.evaluar(t)
                    if (nueva != tasa) {
                        runCatching { c.setParameters(Bundle().apply {
                            putInt(MediaCodec.PARAMETER_KEY_VIDEO_BITRATE, nueva * 1000)
                        }) }
                        tasa = nueva
                    }
                    // Frenar antes de codificar. No descartar deltas ya producidos al llenar la ventana.
                    val esperar = paso == ControlTasa.Paso.ESPERAR
                    if (esperar != suspendido) {
                        runCatching { c.setParameters(Bundle().apply {
                            putInt(MediaCodec.PARAMETER_KEY_SUSPEND, if (esperar) 1 else 0)
                        }) }
                        suspendido = esperar
                    }
                    if (esperar) { Thread.sleep(5); continue }
                    if (paso == ControlTasa.Paso.RECUPERAR) pedirClave()
                }
                val i = c.dequeueOutputBuffer(info, 100_000L)
                if (i < 0) continue
                val buf = c.getOutputBuffer(i)
                val clave = info.flags and MediaCodec.BUFFER_FLAG_KEY_FRAME != 0
                val config = info.flags and MediaCodec.BUFFER_FLAG_CODEC_CONFIG != 0
                if (buf != null && info.size > 0 && !config && (clave || !esperandoClave)) {
                    val datos = ByteArray(info.size)
                    buf.position(info.offset)
                    buf.get(datos, 0, info.size)
                    val enviado = cliente.enviarVideo(w, h, clave, datos) { numero ->
                        flujo?.enviado(numero, ahora(), datos.size)
                    }
                    if (enviado) {
                        if (clave) esperandoClave = false
                    } else if (flujo == null) pedirClave()
                    else if (activa && cliente.rol == ClienteRelay.Rol.ASISTIDO) {
                        // El escritor TCP sigue bloqueado incluso tras el plazo de recuperación.
                        throw java.io.IOException("No se pudo enviar el video")
                    }
                }
                c.releaseOutputBuffer(i, false)
                if (info.flags and MediaCodec.BUFFER_FLAG_END_OF_STREAM != 0) break
            }
        } catch (e: Exception) {
            manejador.post {
                if (activa && codificador === c) { detener(); alTerminar("Falló el codificador de video.") }
            }
        }
    }

    private fun reconfigurar(w: Int, hNuevo: Int) {
        cerrarCodificador()
        ancho = w
        alto = hNuevo
        try {
            val c = crearCodificador(w, hNuevo)
            virtual?.resize(w, hNuevo, densidad)
            virtual?.surface = superficie
            arrancarSalida(c, w, hNuevo)
        } catch (e: Exception) {
            detener()
            alTerminar("No se pudo seguir transmitiendo después de girar la pantalla.")
        }
    }

    private fun cerrarCodificador() {
        val c = codificador ?: return
        codificador = null
        virtual?.surface = null
        runCatching { c.stop() }
        salida?.join(500)
        salida = null
        runCatching { c.release() }
        runCatching { superficie?.release() }
        superficie = null
    }

    companion object {
        const val MIME = "video/x-vnd.on2.vp8"

        /** true si el teléfono tiene un codificador VP8 (todos los Android 10+ traen uno por software). */
        fun hayVp8(): Boolean = runCatching {
            android.media.MediaCodecList(android.media.MediaCodecList.REGULAR_CODECS).codecInfos.any { info ->
                info.isEncoder && info.supportedTypes.any { it.equals(MIME, ignoreCase = true) }
            }
        }.getOrDefault(false)
    }
}
