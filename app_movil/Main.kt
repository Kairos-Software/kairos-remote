package ar.com.grupokairos.remote
import android.app.Activity
import android.content.*
import android.os.*
import android.view.*
import android.widget.*
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.security.keystore.*
import java.security.KeyStore
import javax.crypto.*
import java.net.URL
import javax.net.ssl.HttpsURLConnection
import org.json.JSONArray
import org.json.JSONObject
import android.app.ActivityManager

class Main: Activity() {
    private val prefs by lazy { getSharedPreferences("local",0) }
    private val timer=Handler(Looper.getMainLooper())
    private lateinit var status: TextView
    private lateinit var id: TextView
    private var active=false
    private var busy=false
    private var enrolled=false
    private val sync=Runnable { refresh() }
    private fun dp(n:Int)=(n*resources.displayMetrics.density).toInt()
    private fun color(hex:String)=Color.parseColor("#"+hex)
    private fun shape(tone:String)=GradientDrawable().apply {
        setColor(color(tone)); cornerRadius=dp(14).toFloat()
        setStroke(dp(1),color("244664"))
    }
    private fun LinearLayout.line(label:String,size:Int=15,tone:String="B7CDE1")=
        TextView(this@Main).also {
            it.text=label; it.textSize=size.toFloat(); it.setTextColor(color(tone))
            it.setPadding(0,dp(7),0,dp(7)); addView(it)
        }
    private fun LinearLayout.action(label:String,task:()->Unit){
        addView(Button(this@Main).apply {
            text=label; isAllCaps=false; setTextColor(color("071426"))
            background=shape("51E4FA"); setOnClickListener { task() }
        })
    }
    private fun LinearLayout.card(title:String):LinearLayout {
        val section=LinearLayout(this@Main).apply {
            orientation=LinearLayout.VERTICAL; background=shape("10243C")
            setPadding(dp(18),dp(14),dp(18),dp(18)); line(title,19,"FFFFFF")
        }
        val wide=orientation==LinearLayout.HORIZONTAL
        addView(section,LinearLayout.LayoutParams(if(wide)0 else -1,-2,if(wide)1f else 0f).apply {
            setMargins(dp(5),dp(7),dp(5),dp(7))
        })
        return section
    }
    override fun onCreate(state:Bundle?){
        super.onCreate(state)
        val root=LinearLayout(this).apply {
            orientation=LinearLayout.VERTICAL; setPadding(dp(14),dp(30),dp(14),dp(42))
        }
        setContentView(ScrollView(this).apply {
            setBackgroundColor(color("071426"));addView(root)
            setOnApplyWindowInsetsListener { view,insets ->
                view.setPadding(insets.systemWindowInsetLeft,insets.systemWindowInsetTop,
                    insets.systemWindowInsetRight,insets.systemWindowInsetBottom);insets
            }
        })
        root.addView(ImageView(this).apply {
            setImageResource(R.drawable.logo); scaleType=ImageView.ScaleType.FIT_START
        },dp(174),dp(44))
        status=root.line("Consultando el registro…",14,"51E4FA")
        val cards=LinearLayout(this).apply {
            orientation=if(resources.configuration.screenWidthDp>=680)0 else 1
        }
        root.addView(cards)
        with(cards.card("Recibir asistencia")){
            line("ID DE ESTE DISPOSITIVO",12)
            this@Main.id=line("",29,"FFFFFF"); showId()
            action("Copiar ID"){
                val value=prefs.getString("id","")!!
                if(value.isNotEmpty()&&!prefs.getBoolean("hide",false)){
                    getSystemService(ClipboardManager::class.java).setPrimaryClip(ClipData.newPlainText("Kairos",value))
                    toast("ID copiado")
                }else toast("No hay un ID visible")
            }
        }
        with(cards.card("Dar asistencia")){
            val field=EditText(this@Main).apply {
                hint="ID de nueve cifras"; inputType=2; setTextColor(Color.WHITE)
                setHintTextColor(color("B7CDE1")); filters=arrayOf(android.text.InputFilter.LengthFilter(9))
            }
            addView(field)
            action("Validar ID"){
                val value=field.text.toString()
                toast(when{
                    !value.matches(Regex("[1-9][0-9]{8}")) -> "Revisá las nueve cifras"
                    value==prefs.getString("id","") -> "Es tu propio equipo"
                    else -> "Formato válido. Sesiones aún no disponibles."
                })
            }
        }
        with(root.card("Ajustes")){
            addView(Switch(this@Main).apply {
                text="Ocultar ID e impedir la copia";setTextColor(Color.WHITE);minHeight=dp(48)
                isChecked=prefs.getBoolean("hide",false)
                setOnCheckedChangeListener { _,yes -> prefs.edit().putBoolean("hide",yes).apply();showId() }
            })
            line("Esta prueba registra modelo y versión de Android al abrir la app. No comparte tu pantalla.",14)
            action("Reintentar registro"){refresh()}
        }
    }
    private fun toast(msg:String)=Toast.makeText(this,msg,Toast.LENGTH_SHORT).show()
    private fun showId(){
        id.text=if(prefs.getBoolean("hide",false))"••• ••• •••"
            else prefs.getString("id","")!!.chunked(3).joinToString(" ").ifEmpty{"—"}
    }
    override fun onResume(){super.onResume();active=true;refresh()}
    override fun onPause(){active=false;timer.removeCallbacks(sync);super.onPause()}
    private fun token():String {
        val store=KeyStore.getInstance("AndroidKeyStore").apply { load(null) }
        val key=store.getKey("device",null) ?: KeyGenerator.getInstance("HmacSHA256","AndroidKeyStore").run {
            init(KeyGenParameterSpec.Builder("device",KeyProperties.PURPOSE_SIGN).build());generateKey()
        }
        return Mac.getInstance("HmacSHA256").run {
            init(key);doFinal("Kairos Remote v1".toByteArray()).joinToString(""){"%02x".format(it)}
        }
    }
    // Hardware para el Gestor de IDs (entrada 032). Android no deja a una app común leer los
    // usuarios del teléfono ni la marca del chip de almacenamiento: no se envían.
    private fun hardware(json:JSONObject){
        runCatching {
            json.put("fabricante",Build.MANUFACTURER.take(64)).put("modelo",Build.MODEL.take(128))
            val chip=if(Build.VERSION.SDK_INT>=31)"${Build.SOC_MANUFACTURER} ${Build.SOC_MODEL}" else Build.HARDWARE
            json.put("procesador","${chip.trim()} (${Runtime.getRuntime().availableProcessors()} CPU)".take(128))
            val memoria=ActivityManager.MemoryInfo()
            getSystemService(ActivityManager::class.java).getMemoryInfo(memoria)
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
            getExternalFilesDirs(null).filterNotNull().drop(1).take(3).forEachIndexed { i,dir ->
                if(Environment.isExternalStorageRemovable(dir))disco("Tarjeta SD","sd${i+1}",dir.path)
            }
            json.put("discos",discos)
        }
    }
    private fun refresh(){
        if(busy||!active)return
        busy=true
        val path=if(enrolled)"heartbeat" else "enroll"
        Thread {
            val result=runCatching {
                val connection=URL("https://kairosremote.grupokairosarg.com/api/v1/"+path).openConnection() as HttpsURLConnection
                try {
                    connection.apply {
                        connectTimeout=7000;readTimeout=7000;instanceFollowRedirects=false
                        requestMethod="POST";doOutput=true
                        setRequestProperty("Authorization","Bearer "+token())
                        setRequestProperty("Content-Type","application/json")
                    }
                    val body=JSONObject().put("nombre_equipo",Build.MODEL).put("sistema","android")
                        .put("version_sistema",Build.VERSION.RELEASE).put("version_kairos","0.1.0")
                    hardware(body)
                    connection.outputStream.use{it.write(body.toString().toByteArray())}
                    require(connection.responseCode in 200..201)
                    val json=JSONObject(connection.inputStream.bufferedReader().use{it.readText()})
                    val code=json.getString("codigo")
                    require(code.matches(Regex("[1-9][0-9]{8}")))
                    code to json.optInt("intervalo",30).coerceIn(15,300)
                } finally {connection.disconnect()}
            }.getOrNull()
            timer.post {
                busy=false
                if(isDestroyed)return@post
                enrolled=result!=null
                if(result!=null)prefs.edit().putString("id",result.first).apply()
                showId();status.text=if(enrolled)"●  En línea" else "Sin conexión al panel · Reintentando"
                timer.removeCallbacks(sync)
                if(active)timer.postDelayed(sync,(result?.second?:60)*1000L)
            }
        }.start()
    }
}
