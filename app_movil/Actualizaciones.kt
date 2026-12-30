package ar.com.grupokairos.remote

import android.app.Activity
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.job.JobInfo
import android.app.job.JobParameters
import android.app.job.JobScheduler
import android.app.job.JobService
import android.content.*
import android.database.MatrixCursor
import android.net.Uri
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.os.ParcelFileDescriptor
import android.provider.OpenableColumns
import org.json.JSONObject
import java.io.File
import java.io.FileNotFoundException

object Actualizaciones {
    private const val TAREA = 50
    private const val AVISO = 3
    private const val INTERVALO = 6 * 60 * 60 * 1000L
    const val ACCION = "ar.com.grupokairos.remote.ACTUALIZAR"
    private fun cuerpo() = JSONObject().put("arquitectura", "android")

    fun programar(app: Context) {
        val tareas = app.getSystemService(JobScheduler::class.java)
        if (tareas.getPendingJob(TAREA) != null) return
        tareas.schedule(JobInfo.Builder(TAREA, ComponentName(app, BuscarActualizacion::class.java))
            .setRequiredNetworkType(JobInfo.NETWORK_TYPE_ANY).setPeriodic(INTERVALO).setPersisted(true).build())
    }

    fun cancelar(app: Context) {
        app.getSystemService(JobScheduler::class.java).cancel(TAREA)
    }

    class Error(mensaje: String) : Exception(mensaje)

    /** Hilo de trabajo. Serializar la consulta automática y la manual para no pisar la descarga. */
    @Synchronized fun buscar(app: Context): Paquete? {
        val r = Panel.post("actualizacion", cuerpo())
        if (r.estado == 403) throw Error("El equipo no está habilitado para actualizar.")
        if (r.estado == 404) throw Error("Todavía no hay un paquete de Android publicado.")
        if (r.estado != 200) throw Error(Panel.textoError(r))
        val json = requireNotNull(r.json)
        val version = json.get("version") as String
        val paquete = Paquete(version, json.get("sha256") as String, (json.get("tamano") as Int).toLong())
        if (!Paquete.masNueva(version, VERSION_APP)) return null
        val destino = ArchivoApk.archivo(app, paquete.hash)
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
        return paquete
    }

    fun avisar(app: Context, paquete: Paquete) {
        val nm = app.getSystemService(NotificationManager::class.java)
        if (!nm.areNotificationsEnabled()) return
        ServicioRemoto.canales(app)
        val abrir = PendingIntent.getActivity(app, AVISO, Intent(app, Ajustes::class.java).setAction(ACCION),
            PendingIntent.FLAG_IMMUTABLE or PendingIntent.FLAG_UPDATE_CURRENT)
        nm.notify(AVISO, ServicioRemoto.constructor(app, ServicioRemoto.CANAL_ESTADO)
            .setSmallIcon(R.drawable.icon).setContentTitle("Kairos Remote · ${paquete.version} disponible")
            .setContentText("Tocá para actualizar. Android te pedirá confirmación.")
            .setContentIntent(abrir).setAutoCancel(true).build())
    }

    fun instalar(pantalla: Activity, paquete: Paquete) {
        check(Sesiones.rol == ClienteRelay.Rol.NINGUNO)
        val uri = Uri.parse("content://${pantalla.packageName}.apk/${paquete.hash}.apk")
        pantalla.startActivity(Intent(Intent.ACTION_VIEW).setDataAndType(uri, ArchivoApk.MIME)
            .addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION))
    }
}

/** Android puede diferir la consulta si falta red o el equipo está en reposo. */
class BuscarActualizacion : JobService() {
    private var vigente: JobParameters? = null
    override fun onStartJob(params: JobParameters): Boolean {
        vigente = params
        Thread {
            val resultado = runCatching { Actualizaciones.buscar(this) }
            Handler(Looper.getMainLooper()).post {
                if (vigente !== params) return@post
                vigente = null
                resultado.getOrNull()?.let { runCatching { Actualizaciones.avisar(this, it) } }
                jobFinished(params, false)
            }
        }.start()
        return true
    }
    override fun onStopJob(params: JobParameters): Boolean {
        vigente = null
        return false
    }
}

/** FileProvider mínimo sin AndroidX. Solo admite el APK verificado de la caché privada,
 * con permiso temporal de lectura sobre una URI exacta. Nunca interpretar rutas externas. */
class ArchivoApk : ContentProvider() {
    companion object {
        const val MIME = "application/vnd.android.package-archive"
        fun archivo(app: Context, hash: String): File {
            require(hash.matches(Regex("[0-9a-f]{64}")))
            return File(app.cacheDir, "kairos-$hash.apk")
        }
    }

    private fun resolver(uri: Uri): File {
        val app = requireNotNull(context)
        val hash = uri.lastPathSegment?.removeSuffix(".apk") ?: throw FileNotFoundException()
        if (uri.toString() != "content://${app.packageName}.apk/$hash.apk") throw FileNotFoundException()
        return archivo(app, hash).takeIf { it.isFile } ?: throw FileNotFoundException()
    }

    override fun onCreate() = true
    override fun getType(uri: Uri) = MIME
    override fun openFile(uri: Uri, mode: String): ParcelFileDescriptor {
        if (mode != "r") throw FileNotFoundException()
        return ParcelFileDescriptor.open(resolver(uri), ParcelFileDescriptor.MODE_READ_ONLY)
    }
    override fun query(uri: Uri, projection: Array<out String>?, selection: String?,
                       selectionArgs: Array<out String>?, sortOrder: String?): MatrixCursor {
        val fichero = resolver(uri)
        val permitidas = arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE)
        val columnas = projection?.filter { it in permitidas }?.toTypedArray() ?: permitidas
        return MatrixCursor(columnas).apply {
            addRow(columnas.map { if (it == OpenableColumns.SIZE) fichero.length() else "KairosRemote-android.apk" })
        }
    }
    override fun insert(uri: Uri, values: ContentValues?): Uri = throw UnsupportedOperationException()
    override fun update(uri: Uri, values: ContentValues?, selection: String?, args: Array<out String>?): Int =
        throw UnsupportedOperationException()
    override fun delete(uri: Uri, selection: String?, args: Array<out String>?): Int = throw UnsupportedOperationException()
}
