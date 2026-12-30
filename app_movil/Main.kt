package ar.com.grupokairos.remote
import android.app.Activity
import android.content.*
import android.os.*
import android.view.*
import android.widget.*
import android.graphics.Color
import android.graphics.drawable.GradientDrawable

const val VERSION_APP="0.5.0"

class Main: Activity() {
    private val prefs by lazy { getSharedPreferences("local",0) }
    private lateinit var relayEstado: TextView
    private lateinit var recibirEstado: TextView
    private lateinit var conectar: Button
    private lateinit var campo: EditText
    private lateinit var clave: EditText
    private var enviando=false
    private var visible=false
    private val alCambiar: ()->Unit = { mostrarSesion() }
    private lateinit var status: TextView
    private lateinit var id: TextView
    private var enrolled=false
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
    private fun LinearLayout.action(label:String,task:()->Unit):Button =
        Button(this@Main).apply {
            text=label; isAllCaps=false; setTextColor(color("071426"))
            background=shape("51E4FA"); setOnClickListener { task() }
        }.also { addView(it) }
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
    @Suppress("DEPRECATION")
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
            recibirEstado=line("",13)
            recibirEstado.setOnClickListener { abrirRecibir() }
        }
        with(cards.card("Dar asistencia")){
            campo=EditText(this@Main).apply {
                hint="ID de nueve cifras"; inputType=2; setTextColor(Color.WHITE)
                setHintTextColor(color("B7CDE1")); filters=arrayOf(android.text.InputFilter.LengthFilter(11))
            }
            addView(campo)
            clave=EditText(this@Main).apply {
                hint="Contraseña del equipo (opcional)"; setTextColor(Color.WHITE); setHintTextColor(color("B7CDE1"))
                inputType=android.text.InputType.TYPE_CLASS_TEXT or android.text.InputType.TYPE_TEXT_VARIATION_PASSWORD
                filters=arrayOf(android.text.InputFilter.LengthFilter(128))
            }
            addView(clave)
            conectar=action("Conectar"){ conectarOCancelar() }
            relayEstado=line("",13)
        }
        with(root.card("Ajustes")){
            line("Recibir asistencia, permisos del teléfono, contraseña de acceso, calidad de la pantalla compartida y privacidad.",14)
            action("Abrir ajustes"){ startActivity(Intent(this@Main,Ajustes::class.java)) }
            action("Reintentar registro"){Registro.refresh()}
        }
        // Android 13+: las solicitudes de asistencia llegan por notificación. Se pide una sola vez;
        // después se maneja desde Ajustes.
        if(Build.VERSION.SDK_INT>=33&&!prefs.getBoolean("pidio_avisos",false)&&
            checkSelfPermission(android.Manifest.permission.POST_NOTIFICATIONS)!=android.content.pm.PackageManager.PERMISSION_GRANTED){
            prefs.edit().putBoolean("pidio_avisos",true).apply()
            requestPermissions(arrayOf(android.Manifest.permission.POST_NOTIFICATIONS),1)
        }
    }
    // Hay una solicitud esperando o una sesión en curso en este teléfono.
    private fun abrirRecibir(){
        when{
            Sesiones.pendiente!=null -> startActivity(Intent(this,Compartir::class.java))
            Sesiones.asistido -> {}
            else -> startActivity(Intent(this,Ajustes::class.java))
        }
    }
    private fun toast(msg:String)=Toast.makeText(this,msg,Toast.LENGTH_SHORT).show()
    // Sesiones como técnico (entrada 037): pedir por ID, cancelar y abrir el visor al aceptar.
    private fun conectarOCancelar(){
        if(Sesiones.rol==ClienteRelay.Rol.PREGUNTANDO){ abrirRecibir(); return }
        if(Sesiones.rol!=ClienteRelay.Rol.NINGUNO){ Sesiones.terminar(); return }
        val value=campo.text.toString().filter{it.isDigit()}
        when{
            !value.matches(Regex("[1-9][0-9]{8}")) -> toast("Revisá las nueve cifras")
            value==prefs.getString("id","") -> toast("Es tu propio equipo")
            !Sesiones.disponible -> toast("Ver otros equipos requiere Android 10 o posterior por ahora.")
            !Sesiones.conectado -> toast("Sin conexión con el servicio de sesiones. Se reintenta solo.")
            enviando -> {}
            else -> {
                enviando=true; conectar.isEnabled=false
                Sesiones.pedir(value.toLong(),clave.text.toString()){ ok ->
                    enviando=false; conectar.isEnabled=true
                    if(!ok) toast("No se pudo enviar la solicitud. Probá de nuevo.")
                }
            }
        }
    }
    private fun mostrarSesion(){
        if(!::conectar.isInitialized)return
        val rol=Sesiones.rol
        if(rol==ClienteRelay.Rol.VIENDO){
            if(visible) startActivity(Intent(this,Visor::class.java))
            return
        }
        conectar.text=when(rol){
            ClienteRelay.Rol.PIDIENDO -> "Cancelar solicitud"
            ClienteRelay.Rol.ASISTIDO -> "Finalizar sesión"
            ClienteRelay.Rol.PREGUNTANDO -> "Responder solicitud"
            else -> "Conectar"
        }
        campo.isEnabled=rol==ClienteRelay.Rol.NINGUNO
        clave.isEnabled=rol==ClienteRelay.Rol.NINGUNO
        relayEstado.text=when{
            rol==ClienteRelay.Rol.PIDIENDO -> "Esperando la respuesta de ${Sesiones.destino.toString().chunked(3).joinToString(" ")}…"
            rol==ClienteRelay.Rol.ASISTIDO -> "Este teléfono está compartiendo su pantalla con ${Sesiones.tecnico}."
            rol==ClienteRelay.Rol.PREGUNTANDO -> "Hay una solicitud de asistencia esperando respuesta."
            !Sesiones.disponible -> "Ver otros equipos requiere Android 10 o posterior por ahora."
            !enrolled -> "Las sesiones se habilitan cuando el dispositivo está en línea."
            Sesiones.conectado -> "Servicio de sesiones conectado. Con la contraseña del equipo se entra sin esperar que acepten."
            else -> "Conectando con el servicio de sesiones…"
        }
        val p=Preferencias(this)
        recibirEstado.setTextColor(color(if(Sesiones.asistido||Sesiones.pendiente!=null)"FFB547" else "B7CDE1"))
        recibirEstado.text=when{
            Sesiones.asistido -> "●  Compartiendo la pantalla. Se termina con Finalizar en la notificación."
            Sesiones.pendiente!=null -> "●  Solicitud de asistencia: tocá acá para responder."
            !Sesiones.disponible -> "Recibir asistencia requiere Android 10 o posterior."
            !p.aceptarSolicitudes -> "Las solicitudes están desactivadas (Ajustes)."
            p.segundoPlano&&!getSystemService(android.app.NotificationManager::class.java).areNotificationsEnabled() ->
                "Activá las notificaciones en Ajustes para ver las solicitudes con la app cerrada."
            p.permitirControl&&!Complemento.activo(this) -> "Pueden ver este teléfono. Para que también lo controlen, instalá y activá el complemento de control (Ajustes)."
            p.segundoPlano -> "Listo para recibir asistencia, también con la app cerrada."
            else -> "Listo para recibir asistencia mientras la app está abierta."
        }
    }
    private fun showId(){
        id.text=if(prefs.getBoolean("hide",false))"••• ••• •••"
            else prefs.getString("id","")!!.chunked(3).joinToString(" ").ifEmpty{"—"}
    }
    private val registro: (Boolean) -> Unit = {
        enrolled=it
        showId()
        status.text=if(it)"●  En línea" else "Sin conexión al panel · Reintentando"
        mostrarSesion()
    }
    override fun onStart(){
        super.onStart()
        ServicioRemoto.reabrir()
        Sesiones.usar()
        Registro.iniciar(this,registro)
    }
    override fun onStop(){
        Registro.soltar(registro)
        Sesiones.soltar()
        super.onStop()
    }
    override fun onPause(){
        visible=false
        Sesiones.dejar(alCambiar)
        super.onPause()
    }
    override fun onResume(){
        super.onResume()
        visible=true
        Sesiones.escuchar(alCambiar)
        ServicioRemoto.actualizar(this)
        showId()
        mostrarSesion()
    }
}
