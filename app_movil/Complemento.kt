// Conexión con el complemento «Kairos Remote Control» (entrada 040), el APK aparte que tiene el
// servicio de accesibilidad (app_movil/control). La app principal no lo incluye para que Play Protect
// no bloquee su instalación. Durante una sesión con control, la app se conecta a ServicioControl
// (permiso de firma: solo funciona si los dos APK están firmados con la misma clave) y le manda cada
// acción en texto (CodigoAccion).
package ar.com.grupokairos.remote

import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.ServiceConnection
import android.os.Bundle
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.Message
import android.os.Messenger
import android.provider.Settings

object Complemento {
    const val PAQUETE = "ar.com.grupokairos.remote.control"
    private const val SERVICIO = "$PAQUETE.ServicioControl"
    const val DESCARGA = "https://kairosremote.grupokairosarg.com/descargas/"

    @Volatile private var mensajero: Messenger? = null
    private var conexion: ServiceConnection? = null

    // Respuestas del complemento: lo que se copia con Ctrl+C o Ctrl+X va al portapapeles del técnico.
    private val respuestas = Messenger(object : Handler(Looper.getMainLooper()) {
        override fun handleMessage(m: Message) {
            if (m.what == 3) runCatching { m.data?.getString("texto") }.getOrNull()
                ?.takeIf { it.isNotEmpty() }?.let { Sesiones.enviarPortapapeles(it) }
        }
    })

    fun instalado(contexto: Context): Boolean =
        runCatching { contexto.packageManager.getPackageInfo(PAQUETE, 0); true }.getOrDefault(false)

    /** Instalado y con su servicio de accesibilidad activado en los ajustes de Android. */
    fun activo(contexto: Context): Boolean {
        if (!instalado(contexto)) return false
        val lista = Settings.Secure.getString(contexto.contentResolver, Settings.Secure.ENABLED_ACCESSIBILITY_SERVICES) ?: return false
        return lista.split(':').any {
            it.equals("$PAQUETE/$PAQUETE.Accesibilidad", ignoreCase = true) || it.equals("$PAQUETE/.Accesibilidad", ignoreCase = true)
        }
    }

    /** Al empezar una sesión con control. Hilo principal. */
    fun conectar(contexto: Context) {
        if (conexion != null || !instalado(contexto)) return
        val c = object : ServiceConnection {
            override fun onServiceConnected(n: ComponentName?, b: IBinder?) { mensajero = b?.let { Messenger(it) } }
            override fun onServiceDisconnected(n: ComponentName?) { mensajero = null }
        }
        val ok = runCatching {
            contexto.applicationContext.bindService(Intent().setClassName(PAQUETE, SERVICIO), c, Context.BIND_AUTO_CREATE)
        }.getOrDefault(false)
        if (ok) conexion = c
    }

    /** Hilo principal. */
    fun desconectar(contexto: Context) {
        val c = conexion ?: return
        conexion = null
        mensajero = null
        runCatching { contexto.applicationContext.unbindService(c) }
    }

    /** Desde cualquier hilo. Sin complemento conectado, la acción se descarta. */
    fun enviar(a: Accion) {
        val m = mensajero ?: return
        runCatching {
            m.send(Message.obtain(null, 1).apply {
                data = Bundle().apply { putString("a", CodigoAccion.codificar(a)) }
                replyTo = respuestas
            })
        }
    }
}
