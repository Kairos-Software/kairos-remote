package ar.com.grupokairos.remote

import android.app.ActivityManager
import android.content.Context
import android.os.*
import org.json.JSONArray
import org.json.JSONObject

/** Un solo ciclo de alta y presencia para la pantalla y el servicio. No retiene actividades ocultas. */
object Registro {
    private lateinit var app: Context
    private val timer = Handler(Looper.getMainLooper())
    private val sync = Runnable { refresh() }
    private val oyentes = mutableSetOf<(Boolean) -> Unit>()
    private var busy = false
    private var enrolled = false
    private var generacion = 0

    fun iniciar(contexto: Context, oyente: (Boolean) -> Unit) {
        app = contexto.applicationContext
        oyentes += oyente
        if (enrolled) oyente(true)
        if (oyentes.size == 1) refresh()
    }

    fun soltar(oyente: (Boolean) -> Unit) {
        oyentes -= oyente
        if (oyentes.isEmpty()) detener()
    }

    fun detener() {
        generacion++
        busy = false
        oyentes.clear()
        timer.removeCallbacks(sync)
    }

    fun refresh() {
        if (busy || oyentes.isEmpty()) return
        timer.removeCallbacks(sync)
        busy = true
        val turno = generacion
        val ruta = if (enrolled) "heartbeat" else "enroll"
        val prefs = Preferencias(app)
        val cuenta = prefs.cuenta
        Thread {
            val result = runCatching {
                val body = JSONObject().put("nombre_equipo", Build.MODEL).put("sistema", "android")
                    .put("version_sistema", Build.VERSION.RELEASE).put("version_kairos", VERSION_APP)
                    // Entrada 054: si la app vuelve a quedar disponible sola al encender el teléfono.
                    .put("inicio_automatico", prefs.segundoPlano && prefs.iniciarConTelefono)
                hardware(body)
                bateria(body)
                val r = Panel.post(ruta, body)
                require(r.estado in 200..201)
                val json = requireNotNull(r.json)
                require(json.getString("codigo").matches(Regex("[1-9][0-9]{8}")))
                json
            }.getOrNull()
            timer.post {
                if (turno != generacion) return@post
                busy = false
                enrolled = result != null
                if (result != null) {
                    app.getSharedPreferences("local", 0).edit().putString("id", result.getString("codigo")).apply()
                    if (prefs.cuenta == cuenta && result.has("cuenta")) {
                        val nueva = result.optString("cuenta", "").take(150)
                        if (nueva != cuenta) prefs.cuentaNombre = ""
                        prefs.cuenta = nueva
                    }
                    if (!Sesiones.conectado) runCatching { Sesiones.arrancar(app, tokenDispositivo(), VERSION_APP) }
                    runCatching { Actualizaciones.programar(app) }
                    prefs.sincronizarClave()
                }
                oyentes.toList().forEach { it(enrolled) }
                timer.postDelayed(sync, (result?.optInt("intervalo", 30) ?: 60).coerceIn(15, 300) * 1000L)
            }
        }.start()
    }

    // Hardware para el Gestor de IDs (entrada 032). Android no deja a una app común leer los
    // usuarios del teléfono ni la marca del chip de almacenamiento: no se envían.
    private fun hardware(json:JSONObject){
        runCatching {
            json.put("fabricante",Build.MANUFACTURER.take(64)).put("modelo",Build.MODEL.take(128))
            val chip=if(Build.VERSION.SDK_INT>=31)"${Build.SOC_MANUFACTURER} ${Build.SOC_MODEL}" else Build.HARDWARE
            json.put("procesador","${chip.trim()} (${Runtime.getRuntime().availableProcessors()} CPU)".take(128))
            val memoria=ActivityManager.MemoryInfo()
            app.getSystemService(ActivityManager::class.java).getMemoryInfo(memoria)
            json.put("memoria","${memoria.totalMem/1048576} MiB")
            val discos=JSONArray()
            fun disco(nombre:String,ruta:String,path:String){
                val st=StatFs(path)
                val total=st.totalBytes
                val libre=minOf(st.availableBytes,total)
                discos.put(JSONObject().put("modelo",nombre).put("capacidad",total).put("particiones",
                    JSONArray().put(JSONObject().put("unidad",ruta).put("etiqueta",nombre).put("total",total).put("libre",libre))))
            }
            disco("Almacenamiento interno","/data",Environment.getDataDirectory().path)
            app.getExternalFilesDirs(null).filterNotNull().drop(1).take(3).forEachIndexed { i,dir ->
                if(Environment.isExternalStorageRemovable(dir))disco("Tarjeta SD","sd${i+1}",dir.path)
            }
            json.put("discos",discos)
        }
    }
    // Batería para el panel y «Mis equipos» (entrada 042): porcentaje y si está con el cargador.
    // El aviso del sistema es «pegajoso»: se lee sin registrar un receptor permanente.
    private fun bateria(json:JSONObject){
        runCatching {
            val estado=app.registerReceiver(null,android.content.IntentFilter(android.content.Intent.ACTION_BATTERY_CHANGED))
                ?: return
            val presente=estado.getBooleanExtra(android.os.BatteryManager.EXTRA_PRESENT,true)
            val nivel=estado.getIntExtra(android.os.BatteryManager.EXTRA_LEVEL,-1)
            val escala=estado.getIntExtra(android.os.BatteryManager.EXTRA_SCALE,-1)
            if(!presente||nivel<0||escala<=0){ json.put("bateria",JSONObject.NULL).put("cargando",JSONObject.NULL); return }
            json.put("bateria",(nivel*100/escala).coerceIn(0,100))
            json.put("cargando",estado.getIntExtra(android.os.BatteryManager.EXTRA_PLUGGED,0)!=0)
        }
    }
}
