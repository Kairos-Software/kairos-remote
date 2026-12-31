package ar.com.grupokairos.remote

import android.app.NotificationManager
import android.app.PendingIntent
import android.app.job.JobInfo
import android.app.job.JobParameters
import android.app.job.JobScheduler
import android.app.job.JobService
import android.content.BroadcastReceiver
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.content.pm.PackageInstaller
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.widget.Toast
import org.json.JSONObject
import java.io.File
import java.lang.ref.WeakReference
import java.util.concurrent.ConcurrentHashMap

object Actualizaciones {
    private const val TAREA = 50
    private const val REINTENTO = 54
    private const val AVISO = 3
    private const val INTERVALO = 6 * 60 * 60 * 1000L
    private const val MANUAL = "manual"
    private const val SESION = "instalacion"
    private const val PENDIENTE = "confirmacion"
    const val ACCION = "ar.com.grupokairos.remote.ACTUALIZAR"
    private fun cuerpo() = JSONObject().put("arquitectura", "android")
    private fun estado(app: Context) = app.getSharedPreferences("actualizaciones", 0)
    private var ajustes = WeakReference<Ajustes>(null)
    @Volatile private var generacion = 0

    fun visible(pantalla: Ajustes, activa: Boolean) {
        if (activa) ajustes = WeakReference(pantalla)
        else if (ajustes.get() === pantalla) ajustes.clear()
    }

    fun programar(app: Context) {
        val tareas = app.getSystemService(JobScheduler::class.java)
        if (tareas.getPendingJob(TAREA) != null) return
        tareas.schedule(JobInfo.Builder(TAREA, ComponentName(app, BuscarActualizacion::class.java))
            .setRequiredNetworkType(JobInfo.NETWORK_TYPE_ANY).setPeriodic(INTERVALO).setPersisted(true).build())
    }

    fun reintentar(app: Context) {
        app.getSystemService(JobScheduler::class.java).schedule(
            JobInfo.Builder(REINTENTO, ComponentName(app, BuscarActualizacion::class.java))
                .setRequiredNetworkType(JobInfo.NETWORK_TYPE_ANY)
                .setMinimumLatency(Instalacion.REINTENTO_MS).setPersisted(true).build())
    }

    fun cancelar(app: Context) {
        generacion++
        val tareas = app.getSystemService(JobScheduler::class.java)
        tareas.cancel(TAREA)
        tareas.cancel(REINTENTO)
        descartarPendiente(app)
    }

    class Error(mensaje: String) : Exception(mensaje)

    private fun descargar(app: Context): Pair<Paquete, File>? {
        val r = Panel.post("actualizacion", cuerpo())
        if (r.estado == 403) throw Error("El equipo no está habilitado para actualizar.")
        if (r.estado == 404) throw Error("Todavía no hay un paquete de Android publicado.")
        if (r.estado != 200) throw Error(Panel.textoError(r))
        val json = requireNotNull(r.json)
        val version = json.get("version") as String
        val paquete = Paquete(version, json.get("sha256") as String, (json.get("tamano") as Int).toLong())
        if (!Paquete.masNueva(version, VERSION_APP)) return null
        val destino = File(app.cacheDir, "kairos-${paquete.hash}.apk")
        if (!destino.exists() || runCatching { destino.inputStream().use { paquete.verificar(it) } }.isFailure) {
            val parcial = File.createTempFile("kr-", ".part", app.cacheDir)
            try {
                Panel.solicitar("actualizacion/descargar", cuerpo()) { c ->
                    if (c.responseCode != 200) throw Error("No se pudo descargar la actualización.")
                    require(c.getHeaderField("X-Kairos-Version") == version &&
                        c.getHeaderField("X-Kairos-Sha256") == paquete.hash)
                    c.inputStream.use { entrada -> parcial.outputStream().use { paquete.verificar(entrada, it) } }
                }
                check(parcial.renameTo(destino))
            } finally { parcial.delete() }
        }
        // La firma y la autorización final las comprueba el instalador del sistema.
        @Suppress("DEPRECATION")
        val info = requireNotNull(app.packageManager.getPackageArchiveInfo(destino.path, 0))
        @Suppress("DEPRECATION")
        require(info.packageName == app.packageName && info.versionName == version &&
            info.versionCode > app.packageManager.getPackageInfo(app.packageName, 0).versionCode)
        return paquete to destino
    }

    enum class Resultado(val texto: String) {
        AL_DIA("Ya tenés la última versión."),
        ESPERAR("Hay una sesión en curso o hubo una durante la búsqueda. Volvemos a intentar en 10 minutos."),
        INSTALANDO("Actualización verificada y enviada a Android. Confirmá la instalación si te lo pide."),
        CANCELADA("Se canceló la búsqueda.")
    }

    /** Un único camino para la tarea y Ajustes. No retener el candado del relay durante la descarga. */
    fun actualizar(app: Context, manual: Boolean, vigente: () -> Boolean): Resultado {
        val turno = generacion
        return instalar(app, manual) { turno == generacion && vigente() }
    }

    @Synchronized private fun instalar(app: Context, manual: Boolean, vigente: () -> Boolean): Resultado {
        if (!vigente()) return Resultado.CANCELADA
        val inicio = Sesiones.solicitudes
        fun libre() = Instalacion.permitida(Sesiones.rol, inicio, Sesiones.solicitudes)
        if (!libre()) return Resultado.ESPERAR
        val (paquete, apk) = descargar(app) ?: return Resultado.AL_DIA
        if (!vigente()) return Resultado.CANCELADA
        if (!libre()) return Resultado.ESPERAR

        val instalador = app.packageManager.packageInstaller
        // Una confirmación descartada u oculta por falta de permisos se puede volver a solicitar.
        descartarPendiente(app)
        val anterior = estado(app).getInt(SESION, -1)
        if (anterior >= 0 && instalador.getSessionInfo(anterior) != null) return Resultado.INSTALANDO
        val parametros = PackageInstaller.SessionParams(PackageInstaller.SessionParams.MODE_FULL_INSTALL).apply {
            setAppPackageName(app.packageName)
            setSize(paquete.tamano)
            if (Build.VERSION.SDK_INT >= 31)
                setRequireUserAction(PackageInstaller.SessionParams.USER_ACTION_NOT_REQUIRED)
        }
        val id = instalador.createSession(parametros)
        var enviada = false
        try {
            instalador.openSession(id).use { sesion ->
                sesion.openWrite("base.apk", 0, paquete.tamano).use { salida ->
                    apk.inputStream().use { paquete.verificar(it, salida) }
                    sesion.fsync(salida)
                }
                val resultado = Intent(app, ResultadoInstalacion::class.java).putExtra(MANUAL, manual)
                val flags = if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0
                val receptor = PendingIntent.getBroadcast(app, id, resultado, flags or PendingIntent.FLAG_UPDATE_CURRENT)
                if (!vigente()) return Resultado.CANCELADA
                estado(app).edit().putInt(SESION, id).apply()
                enviada = Sesiones.siLibre(inicio) { sesion.commit(receptor.intentSender) }
                return if (enviada) Resultado.INSTALANDO else Resultado.ESPERAR
            }
        } finally {
            if (!enviada) {
                runCatching { instalador.abandonSession(id) }
                if (estado(app).getInt(SESION, -1) == id) limpiar(app)
            }
        }
    }

    fun limpiar(app: Context) {
        estado(app).edit().remove(SESION).remove(PENDIENTE).apply()
        app.getSystemService(NotificationManager::class.java).cancel(AVISO)
    }

    private fun descartarPendiente(app: Context) {
        val p = estado(app)
        if (!p.getBoolean(PENDIENTE, false)) return
        val id = p.getInt(SESION, -1)
        limpiar(app)
        runCatching { app.packageManager.packageInstaller.abandonSession(id) }
    }

    private fun esperar(app: Context) {
        descartarPendiente(app)
        reintentar(app)
    }

    @Suppress("DEPRECATION")
    fun resultado(app: Context, respuesta: Intent) {
        val id = respuesta.getIntExtra(PackageInstaller.EXTRA_SESSION_ID, -1)
        if (id < 0 || id != estado(app).getInt(SESION, -1)) return
        val pantalla = ajustes.get()?.takeIf { respuesta.getBooleanExtra(MANUAL, false) && !it.isFinishing }
        val codigo = respuesta.getIntExtra(PackageInstaller.EXTRA_STATUS, PackageInstaller.STATUS_FAILURE)
        if (codigo != PackageInstaller.STATUS_PENDING_USER_ACTION) {
            limpiar(app)
            if (codigo != PackageInstaller.STATUS_SUCCESS)
                pantalla?.resultadoInstalacion(if (codigo == PackageInstaller.STATUS_FAILURE_ABORTED)
                    "Se canceló la instalación." else "Android no pudo instalar la actualización. Revisá los permisos y el espacio disponible.")
            return
        }
        estado(app).edit().putBoolean(PENDIENTE, true).apply()
        if (Sesiones.rol != ClienteRelay.Rol.NINGUNO) {
            esperar(app)
            pantalla?.resultadoInstalacion(Resultado.ESPERAR.texto)
            return
        }
        val confirmar = respuesta.getParcelableExtra<Intent>(Intent.EXTRA_INTENT)
        if (confirmar == null) {
            descartarPendiente(app)
            pantalla?.resultadoInstalacion("Android no entregó la confirmación. Volvé a buscar.")
            return
        }
        val abrir = Intent(app, Ajustes::class.java).setAction(ACCION)
            .putExtra(SESION, id).putExtra(Intent.EXTRA_INTENT, confirmar)
        if (pantalla != null && confirmar(pantalla, abrir)) return
        val nm = app.getSystemService(NotificationManager::class.java)
        if (!nm.areNotificationsEnabled()) return
        ServicioRemoto.canales(app)
        val toque = PendingIntent.getActivity(app, id, abrir,
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
        nm.notify(AVISO, ServicioRemoto.constructor(app, ServicioRemoto.CANAL_ESTADO)
            .setSmallIcon(R.drawable.icon).setContentTitle("Actualización de Kairos Remote lista")
            .setContentText("Tocá para instalar").setContentIntent(toque).setAutoCancel(true).build())
    }

    /** Al tocar el aviso puede haber empezado una sesión desde que Android pidió confirmar. */
    @Suppress("DEPRECATION")
    fun confirmar(pantalla: Ajustes, aviso: Intent): Boolean {
        val id = aviso.getIntExtra(SESION, -1)
        val p = estado(pantalla)
        if (id < 0 || p.getInt(SESION, -1) != id || !p.getBoolean(PENDIENTE, false)) return false
        val intento = aviso.getParcelableExtra<Intent>(Intent.EXTRA_INTENT) ?: return false
        if (Sesiones.rol != ClienteRelay.Rol.NINGUNO) {
            esperar(pantalla)
            Toast.makeText(pantalla, Resultado.ESPERAR.texto, Toast.LENGTH_LONG).show()
            return true
        }
        return runCatching {
            pantalla.startActivity(intento)
            p.edit().remove(PENDIENTE).apply()
        }.isSuccess
    }
}

class ResultadoInstalacion : BroadcastReceiver() {
    override fun onReceive(contexto: Context, intent: Intent) {
        Actualizaciones.resultado(contexto, intent)
    }
}

/** El trabajo periódico y el reintento pueden coincidir. Android puede diferir ambos. */
class BuscarActualizacion : JobService() {
    private val activos = ConcurrentHashMap<Int, JobParameters>()

    override fun onStartJob(params: JobParameters): Boolean {
        activos[params.jobId] = params
        Thread {
            val resultado = runCatching {
                Actualizaciones.actualizar(applicationContext, false) { activos[params.jobId] === params }
            }.getOrNull()
            Handler(Looper.getMainLooper()).post {
                if (!activos.remove(params.jobId, params)) return@post
                jobFinished(params, false)
                if (resultado == Actualizaciones.Resultado.ESPERAR) Actualizaciones.reintentar(this)
            }
        }.start()
        return true
    }

    override fun onStopJob(params: JobParameters): Boolean {
        activos.remove(params.jobId)
        return false
    }
}
