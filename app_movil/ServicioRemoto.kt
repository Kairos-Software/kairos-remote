// Servicio en primer plano del teléfono asistido (entrada 038).
//
// - Esperando: con «Disponible con la app cerrada» mantiene la conexión con el relay y una
//   notificación fija, para recibir solicitudes sin abrir la app.
// - Compartiendo: Android exige un servicio en primer plano de tipo mediaProjection para capturar
//   la pantalla. La notificación dice con quién se comparte y trae «Finalizar» (requisito: la
//   persona ve la sesión y la puede terminar en cualquier momento).
package ar.com.grupokairos.remote

import android.app.ActivityManager
import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.media.projection.MediaProjectionManager
import android.os.Build
import android.os.IBinder
import android.widget.Toast

class ServicioRemoto : Service() {
    private val registro: (Boolean) -> Unit = { actualizarAviso() }
    private val alCambiar: () -> Unit = { actualizarAviso() }
    private var compartiendo = false
    private var enPrimerPlano = false

    override fun onBind(intent: Intent?): IBinder? = null

    override fun onCreate() {
        super.onCreate()
        instancia = this
        canales(this)
        if (Preferencias(this).id.isNotEmpty() && !Sesiones.conectado) {
            // Poder reconectar con el relay aunque el panel tarde en responder al arrancar.
            runCatching { Sesiones.arrancar(this, tokenDispositivo(), VERSION_APP) }
        }
        Sesiones.usar()
        Sesiones.escuchar(alCambiar)
        Registro.iniciar(this, registro)
    }

    override fun onDestroy() {
        if (instancia === this) instancia = null
        Sesiones.dejarDeCompartir()
        Registro.soltar(registro)
        Sesiones.dejar(alCambiar)
        Sesiones.soltar()
        super.onDestroy()
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (intent?.action == SALIR || saliendo) {
            salir(this)
            return START_NOT_STICKY
        }
        when (intent?.action) {
            COMPARTIR -> compartir(intent)
            FINALIZAR -> { Sesiones.terminar(); finCompartir() }
            else -> esperar()
        }
        return START_STICKY
    }

    private fun esperar() {
        if (compartiendo) return
        if (!Preferencias(this).segundoPlano) {
            if (!enPrimerPlano) primerPlano(notificacionEspera(), Tipo.ESPERA)  // Android exige llamarlo igual
            detenerse()
            return
        }
        primerPlano(notificacionEspera(), Tipo.ESPERA)
    }

    private fun compartir(intent: Intent) {
        val codigo = intent.getIntExtra(EXTRA_CODIGO, 0)
        @Suppress("DEPRECATION")
        val datos: Intent? = intent.getParcelableExtra(EXTRA_DATOS)
        val permisos = intent.getIntExtra(EXTRA_PERMISOS, Protocolo.PERM_VER)
        // Primero el servicio en primer plano de tipo mediaProjection, después pedir la proyección
        // (es el orden que exige Android 14).
        primerPlano(notificacionCompartiendo(), Tipo.PANTALLA)
        val proyeccion = runCatching {
            getSystemService(MediaProjectionManager::class.java).getMediaProjection(codigo, datos!!)
        }.getOrNull()
        if (proyeccion == null) {
            Sesiones.rechazarPendiente(Protocolo.RECHAZO_RECHAZADA)
            finCompartir()
            return
        }
        compartiendo = true
        val error = Sesiones.compartir(this, proyeccion, permisos)
        if (error != null) {
            compartiendo = false
            Toast.makeText(this, error, Toast.LENGTH_LONG).show()
            finCompartir()
        } else primerPlano(notificacionCompartiendo(), Tipo.PANTALLA)
    }

    /** La sesión terminó (por cualquiera de los dos lados): se vuelve a esperar o se cierra el servicio. */
    fun finCompartir() {
        compartiendo = false
        Sesiones.dejarDeCompartir()
        if (!saliendo && Preferencias(this).segundoPlano) primerPlano(notificacionEspera(), Tipo.ESPERA) else detenerse()
    }

    private fun detenerse() {
        if (Build.VERSION.SDK_INT >= 24) stopForeground(STOP_FOREGROUND_REMOVE) else @Suppress("DEPRECATION") stopForeground(true)
        enPrimerPlano = false
        stopSelf()
    }

    private enum class Tipo { ESPERA, PANTALLA }

    private fun primerPlano(n: Notification, tipo: Tipo) {
        enPrimerPlano = true
        when {
            Build.VERSION.SDK_INT >= 34 -> startForeground(ID_NOTIFICACION, n,
                if (tipo == Tipo.PANTALLA) ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION
                else ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE)
            // En Android 10–13 no heredar mediaProjection del manifiesto durante la espera.
            Build.VERSION.SDK_INT >= 29 -> startForeground(ID_NOTIFICACION, n,
                if (tipo == Tipo.PANTALLA) ServiceInfo.FOREGROUND_SERVICE_TYPE_MEDIA_PROJECTION else 0)
            else -> startForeground(ID_NOTIFICACION, n)
        }
    }

    private fun actualizarAviso() {
        val nm = getSystemService(NotificationManager::class.java)
        if (enPrimerPlano && !compartiendo && !saliendo && nm.areNotificationsEnabled()) {
            nm.notify(ID_NOTIFICACION, notificacionEspera())
        }
    }

    private fun abrirApp() = PendingIntent.getActivity(this, 0, Intent(this,
        if (Sesiones.rol == ClienteRelay.Rol.VIENDO) Visor::class.java else Main::class.java)
        .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP or Intent.FLAG_ACTIVITY_SINGLE_TOP),
        PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)

    private fun notificacionEspera(): Notification {
        val salir = PendingIntent.getService(this, 3, Intent(this, ServicioRemoto::class.java).setAction(SALIR),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
        val estado = when {
            Sesiones.rol == ClienteRelay.Rol.VIENDO -> "Sesión en curso"
            !Preferencias(this).aceptarSolicitudes -> "Solicitudes desactivadas"
            Sesiones.conectado -> "Listo para recibir asistencia"
            else -> "Conectando…"
        }
        val id = Preferencias(this).let { if (it.ocultarId || it.id.isEmpty()) "" else " · ID " + it.id.chunked(3).joinToString(" ") }
        return constructor(this, CANAL_ESTADO)
            .setSmallIcon(R.drawable.icon)
            .setContentTitle("Kairos Remote")
            .setContentText("$estado$id")
            .setStyle(Notification.BigTextStyle().bigText("$estado$id"))
            .setOnlyAlertOnce(true)
            .setShowWhen(false)
            .addAction(Notification.Action.Builder(null, "Abrir", abrirApp()).build())
            .addAction(Notification.Action.Builder(null, "Salir", salir).build())
            .setContentIntent(abrirApp())
            .setOngoing(true)
            .build()
    }

    private fun notificacionCompartiendo(): Notification {
        val fin = PendingIntent.getService(this, 1, Intent(this, ServicioRemoto::class.java).setAction(FINALIZAR),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
        val quien = Sesiones.tecnico.ifEmpty { "el técnico" }
        val controla = Sesiones.permisos and Protocolo.PERM_CONTROL != 0
        return constructor(this, CANAL_ESTADO)
            .setSmallIcon(R.drawable.icon)
            .setContentTitle(if (controla) "Controlando este teléfono" else "Compartiendo la pantalla")
            .setContentText("Sesión con $quien. Tocá Finalizar para terminarla.")
            .setContentIntent(abrirApp())
            .setOngoing(true)
            .addAction(Notification.Action.Builder(null, "Finalizar", fin).build())
            .build()
    }

    companion object {
        private const val SALIR = "ar.com.grupokairos.remote.SALIR"
        private var saliendo = false
        fun reabrir() { saliendo = false }

        fun salir(contexto: Context) {
            saliendo = true
            Registro.detener()
            Actualizaciones.cancelar(contexto)
            Sesiones.salir()
            instancia?.detenerse()
            contexto.stopService(Intent(contexto, ServicioRemoto::class.java))
            contexto.getSystemService(NotificationManager::class.java).cancelAll()
            contexto.getSystemService(ActivityManager::class.java).appTasks.forEach { it.finishAndRemoveTask() }
        }

        const val COMPARTIR = "ar.com.grupokairos.remote.COMPARTIR"
        const val FINALIZAR = "ar.com.grupokairos.remote.FINALIZAR"
        const val EXTRA_CODIGO = "codigo"
        const val EXTRA_DATOS = "datos"
        const val EXTRA_PERMISOS = "permisos"
        const val CANAL_ESTADO = "estado"
        const val CANAL_SOLICITUDES = "solicitudes"
        const val ID_NOTIFICACION = 1
        const val ID_SOLICITUD = 2

        @Volatile var instancia: ServicioRemoto? = null
            private set

        /** Arranca o detiene la espera en segundo plano según los ajustes. */
        fun actualizar(contexto: Context) {
            val prefs = Preferencias(contexto)
            val quiere = !saliendo && prefs.segundoPlano && Sesiones.disponible
            val s = instancia
            if (quiere) runCatching { iniciar(contexto, Intent(contexto, ServicioRemoto::class.java)) }
            else if (s != null && !s.compartiendo) s.detenerse()
        }

        /** Desde Compartir, con la respuesta de la ventana «Iniciar transmisión» de Android. */
        fun compartir(contexto: Context, codigo: Int, datos: Intent, permisos: Int) {
            iniciar(contexto, Intent(contexto, ServicioRemoto::class.java).setAction(COMPARTIR)
                .putExtra(EXTRA_CODIGO, codigo).putExtra(EXTRA_DATOS, datos).putExtra(EXTRA_PERMISOS, permisos))
        }

        private fun iniciar(contexto: Context, i: Intent) {
            if (Build.VERSION.SDK_INT >= 26) contexto.startForegroundService(i) else contexto.startService(i)
        }

        fun canales(contexto: Context) {
            if (Build.VERSION.SDK_INT < 26) return
            val nm = contexto.getSystemService(NotificationManager::class.java)
            nm.createNotificationChannel(NotificationChannel(CANAL_ESTADO, "Estado de la conexión", NotificationManager.IMPORTANCE_LOW))
            nm.createNotificationChannel(NotificationChannel(CANAL_SOLICITUDES, "Solicitudes de asistencia",
                NotificationManager.IMPORTANCE_HIGH))
        }

        @Suppress("DEPRECATION")
        fun constructor(contexto: Context, canal: String): Notification.Builder =
            if (Build.VERSION.SDK_INT >= 26) Notification.Builder(contexto, canal)
            else Notification.Builder(contexto).setPriority(
                if (canal == CANAL_SOLICITUDES) Notification.PRIORITY_HIGH else Notification.PRIORITY_LOW)
    }
}

/** Al encender el teléfono, con «Iniciar con el teléfono» activado. */
class Arranque : BroadcastReceiver() {
    override fun onReceive(contexto: Context, intent: Intent) {
        if (intent.action != Intent.ACTION_BOOT_COMPLETED) return
        val prefs = Preferencias(contexto)
        if (prefs.segundoPlano && prefs.iniciarConTelefono && prefs.id.isNotEmpty()) {
            ServicioRemoto.reabrir()
            ServicioRemoto.actualizar(contexto)
        }
    }
}

/** La actualización termina el proceso anterior. No depende de «Iniciar con el teléfono». */
class Reemplazo : BroadcastReceiver() {
    override fun onReceive(contexto: Context, intent: Intent) {
        if (intent.action != Intent.ACTION_MY_PACKAGE_REPLACED) return
        Actualizaciones.limpiar(contexto)
        if (Preferencias(contexto).segundoPlano) {
            ServicioRemoto.reabrir()
            ServicioRemoto.actualizar(contexto)
        }
    }
}
