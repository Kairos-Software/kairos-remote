package ar.com.grupokairos.remote

import android.Manifest
import android.app.Activity
import android.app.AlertDialog
import android.content.ActivityNotFoundException
import android.content.Intent
import android.content.pm.PackageManager
import android.content.res.ColorStateList
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.graphics.drawable.RippleDrawable
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.PowerManager
import android.provider.Settings
import android.text.InputType
import android.text.method.PasswordTransformationMethod
import android.view.Gravity
import android.view.View
import android.view.ViewGroup.LayoutParams.MATCH_PARENT
import android.view.ViewGroup.LayoutParams.WRAP_CONTENT
import android.view.WindowInsets
import android.view.WindowManager
import android.widget.*

class Ajustes : Activity() {
    private val prefs by lazy { Preferencias(this) }
    private val backgroundColor = Color.rgb(7, 20, 38)
    private val panel = Color.rgb(16, 36, 60)
    private val border = Color.rgb(36, 70, 100)
    private val accent = Color.rgb(81, 228, 250)
    private val secondary = Color.rgb(183, 205, 225)
    private val amber = Color.rgb(255, 181, 71)
    private lateinit var accessibility: TextView
    private lateinit var accessibilityButton: Button
    private lateinit var notifications: TextView
    private lateinit var battery: TextView
    private lateinit var notificationButton: Button
    private var notificationDenied = false
    private lateinit var access: TextView
    private lateinit var configure: Button
    private lateinit var remove: Button
    private lateinit var updateButton: Button
    private lateinit var updateState: TextView
    private var checking = false
    private lateinit var deviceId: TextView
    private lateinit var accountState: TextView
    private lateinit var accountForm: LinearLayout
    private lateinit var devices: Button
    private lateinit var accountLogout: Button
    private var dialog: AlertDialog? = null

    private fun dp(n: Int) = (n * resources.displayMetrics.density + 0.5f).toInt()

    private fun shape(tone: Int) = GradientDrawable().apply {
        setColor(tone)
        cornerRadius = dp(14).toFloat()
        setStroke(dp(1), border)
    }

    private fun LinearLayout.line(label: String, size: Int = 14, tone: Int = secondary) =
        TextView(this@Ajustes).apply {
            text = label
            textSize = size.toFloat()
            setTextColor(tone)
            setPadding(0, dp(7), 0, dp(7))
        }.also { addView(it) }

    private fun LinearLayout.card(title: String) = LinearLayout(this@Ajustes).apply {
        orientation = LinearLayout.VERTICAL
        background = shape(panel)
        setPadding(dp(18), dp(14), dp(18), dp(18))
        line(title, 19, Color.WHITE)
    }.also {
        addView(it, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT).apply {
            setMargins(dp(5), dp(7), dp(5), dp(7))
        })
    }

    private fun LinearLayout.action(label: String, primary: Boolean = true, task: () -> Unit) =
        Button(this@Ajustes).apply {
            text = label
            isAllCaps = false
            isSingleLine = false
            minHeight = dp(48)
            setPadding(dp(10), dp(8), dp(10), dp(8))
            setTextColor(if (primary) backgroundColor else accent)
            background = RippleDrawable(ColorStateList.valueOf(0x33000000),
                shape(if (primary) accent else backgroundColor), null)
            setOnClickListener { task() }
        }.also {
            addView(it, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT).apply { topMargin = dp(6) })
        }

    private fun checkedColors(on: Int, off: Int) = ColorStateList(
        arrayOf(intArrayOf(android.R.attr.state_checked), intArrayOf()), intArrayOf(on, off))

    private fun LinearLayout.toggle(label: String, value: Boolean, change: (Boolean) -> Unit) =
        Switch(this@Ajustes).apply {
            text = label
            isSingleLine = false
            textSize = 16f
            setTextColor(Color.WHITE)
            minHeight = dp(48)
            switchPadding = dp(10)
            thumbTintList = checkedColors(accent, secondary)
            trackTintList = checkedColors(Color.rgb(32, 125, 148), border)
            isChecked = value
            setOnCheckedChangeListener { _, checked -> change(checked) }
        }.also { addView(it, MATCH_PARENT, WRAP_CONTENT) }

    @Suppress("DEPRECATION")
    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        // El ancho se calcula con el espacio disponible, incluso en pantalla dividida.
        val root = object : LinearLayout(this) {
            override fun onMeasure(widthMeasureSpec: Int, heightMeasureSpec: Int) {
                val width = minOf(MeasureSpec.getSize(widthMeasureSpec), dp(720))
                super.onMeasure(MeasureSpec.makeMeasureSpec(width, MeasureSpec.EXACTLY), heightMeasureSpec)
            }
        }.apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(14), dp(14), dp(14), dp(42))
        }
        setContentView(ScrollView(this).apply {
            id = android.R.id.list
            isFillViewport = true
            setBackgroundColor(backgroundColor)
            addView(root, FrameLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT, Gravity.CENTER_HORIZONTAL))
            setOnApplyWindowInsetsListener { view, insets ->
                if (Build.VERSION.SDK_INT >= 30) {
                    val bars = insets.getInsets(WindowInsets.Type.systemBars() or WindowInsets.Type.displayCutout())
                    view.setPadding(bars.left, bars.top, bars.right, bars.bottom)
                } else {
                    view.setPadding(insets.systemWindowInsetLeft, insets.systemWindowInsetTop,
                        insets.systemWindowInsetRight, insets.systemWindowInsetBottom)
                }
                insets
            }
        })
        root.addView(Button(this).apply {
            text = "‹ Volver"
            isAllCaps = false
            minHeight = dp(48)
            setTextColor(accent)
            setBackgroundColor(Color.TRANSPARENT)
            setOnClickListener { finish() }
        }, WRAP_CONTENT, WRAP_CONTENT)
        root.line("Ajustes", 28, Color.WHITE)
        root.account()
        root.assistance()
        root.permissions()
        root.security()
        root.performance()
        root.card("Privacidad").toggle("Ocultar ID e impedir la copia", prefs.ocultarId) {
            prefs.ocultarId = it
            ServicioRemoto.actualizar(this@Ajustes)
            showId()
        }
        with(root.card("Acerca de")) {
            line("Kairos Remote · Android", 16, Color.WHITE)
            line("Versión $VERSION_APP")
            deviceId = line("", 16, Color.WHITE)
            line("Android ${Build.VERSION.RELEASE} (API ${Build.VERSION.SDK_INT})")
            updateState = line("Cada 6 horas buscamos actualizaciones sin una sesión en curso. Android puede pedirte que confirmes la instalación.")
            updateButton = action("Buscar actualizaciones") { checkUpdate() }
            history()
            action("Salir", false) { ServicioRemoto.salir(this@Ajustes) }
        }
    }

    private fun LinearLayout.history() {
        line("Historial de versiones", 18, Color.WHITE).setPadding(0, dp(22), 0, dp(4))
        fun LinearLayout.entry(item: Historial.Entrada) {
            val installed = item.version == VERSION_APP
            val title = if (installed) "${item.version} · Instalada" else item.version
            line(title, 16, if (installed) accent else Color.WHITE).apply {
                setTypeface(typeface, android.graphics.Typeface.BOLD)
                setPadding(0, dp(14), 0, dp(2))
            }
            line(item.fechaHora, 13).setPadding(0, 0, 0, 0)
            line(item.resumen, 14, Color.WHITE)
        }
        Historial.entradas.take(Historial.VISIBLES).forEach { entry(it) }
        val older = Historial.entradas.drop(Historial.VISIBLES)
        if (older.isEmpty()) return
        val rest = LinearLayout(this@Ajustes).apply {
            orientation = LinearLayout.VERTICAL
            visibility = View.GONE
            older.forEach { entry(it) }
        }
        addView(rest, MATCH_PARENT, WRAP_CONTENT)
        lateinit var more: Button
        more = action("Ver todo", false) {
            val expand = rest.visibility == View.GONE
            rest.visibility = if (expand) View.VISIBLE else View.GONE
            more.text = if (expand) "Ver menos" else "Ver todo"
        }
    }

    override fun onResume() {
        super.onResume()
        Actualizaciones.visible(this, true)
        if (intent.action == Actualizaciones.ACCION) {
            intent.action = null
            if (!Actualizaciones.confirmar(this, intent))
                Toast.makeText(this, "Volvé a buscar la actualización en Acerca de.", Toast.LENGTH_LONG).show()
            intent.removeExtra(Intent.EXTRA_INTENT)
        }
        refreshPermissions()
        refreshAccess()
        refreshAccount()
        showId()
    }

    override fun onPause() {
        Actualizaciones.visible(this, false)
        super.onPause()
    }

    fun resultadoInstalacion(mensaje: String) {
        updateState.text = mensaje
        Toast.makeText(this, mensaje, Toast.LENGTH_LONG).show()
    }

    private fun checkUpdate() {
        if (checking) return
        checking = true
        updateButton.isEnabled = false
        updateState.text = "Buscando y verificando la actualización…"
        val app = applicationContext
        Thread {
            val result = runCatching {
                Actualizaciones.actualizar(app, true) { !isFinishing && !isDestroyed }.also {
                    if (it == Actualizaciones.Resultado.ESPERAR) Actualizaciones.reintentar(app)
                }
            }
            runOnUiThread {
                if (isDestroyed || isFinishing) return@runOnUiThread
                checking = false
                updateButton.isEnabled = true
                updateState.text = result.getOrNull()?.texto
                    ?: (result.exceptionOrNull() as? Actualizaciones.Error)?.message
                    ?: "No se pudo obtener, verificar o instalar la actualización. Probá de nuevo."
            }
        }.start()
    }

    // ---- Cuenta del panel (entrada 039) ----------------------------------------------------

    private fun LinearLayout.account() = with(card("Cuenta")) {
        accountState = line("", 15, Color.WHITE)
        line("Iniciar sesión no agrega este teléfono a tu cuenta. Podés agregarlo en Mis equipos. " +
            "La contraseña no se guarda en el teléfono.")
        accountForm = LinearLayout(this@Ajustes).apply { orientation = LinearLayout.VERTICAL }
        addView(accountForm, MATCH_PARENT, WRAP_CONTENT)
        val user = EditText(this@Ajustes).apply {
            hint = "Usuario"; setSingleLine(); setTextColor(Color.WHITE); setHintTextColor(secondary)
            inputType = android.text.InputType.TYPE_CLASS_TEXT or android.text.InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
            filters = arrayOf(android.text.InputFilter.LengthFilter(150))
        }
        val pass = accountForm.passwordField("Contraseña")
        accountForm.addView(user, 0, LinearLayout.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
        lateinit var login: Button
        login = accountForm.action("Iniciar sesión") {
            val u = user.text.toString().trim()
            val c = pass.text.toString()
            if (u.isEmpty() || c.isEmpty()) {
                Toast.makeText(this@Ajustes, "Escribí usuario y contraseña.", Toast.LENGTH_SHORT).show()
                return@action
            }
            login.isEnabled = false
            accountState.text = "Verificando…"
            Thread {
                val r = runCatching { Panel.post("vincular", org.json.JSONObject().put("usuario", u).put("clave", c)) }.getOrNull()
                runOnUiThread {
                    if (isDestroyed) return@runOnUiThread
                    login.isEnabled = true
                    pass.text.clear()
                    if (r?.estado == 200 && r.json != null) {
                        prefs.cuenta = r.json.optString("cuenta", u)
                        prefs.cuentaNombre = r.json.optString("nombre", "")
                        user.text.clear()
                    } else Toast.makeText(this@Ajustes, Panel.textoError(r), Toast.LENGTH_LONG).show()
                    refreshAccount()
                }
            }.start()
        }
        devices = action("Mis equipos") { startActivity(Intent(this@Ajustes, MisEquipos::class.java)) }
        accountLogout = action("Cerrar sesión", false) {
            accountLogout.isEnabled = false
            Thread {
                val r = runCatching { Panel.post("desvincular", org.json.JSONObject()) }.getOrNull()
                runOnUiThread {
                    if (isDestroyed) return@runOnUiThread
                    accountLogout.isEnabled = true
                    if (r?.estado == 200) { prefs.cuenta = ""; prefs.cuentaNombre = "" }
                    else Toast.makeText(this@Ajustes, Panel.textoError(r), Toast.LENGTH_LONG).show()
                    refreshAccount()
                }
            }.start()
        }
    }

    private fun refreshAccount() {
        val vinculado = prefs.cuenta.isNotEmpty()
        accountState.text = if (vinculado)
            "●  Sesión iniciada con " + (if (prefs.cuentaNombre.isNotEmpty()) "${prefs.cuentaNombre} (${prefs.cuenta})" else prefs.cuenta)
            else "Sin sesión iniciada"
        accountState.setTextColor(if (vinculado) accent else secondary)
        accountForm.visibility = if (vinculado) View.GONE else View.VISIBLE
        accountLogout.visibility = if (vinculado) View.VISIBLE else View.GONE
        devices.visibility = accountLogout.visibility
    }

    private fun showId() {
        val value = if (prefs.ocultarId) "••• ••• •••"
            else prefs.id.chunked(3).joinToString(" ").ifEmpty { "Sin registrar" }
        deviceId.text = "ID · $value"
    }

    private fun LinearLayout.assistance() = with(card("Recibir asistencia")) {
        toggle("Aceptar solicitudes", prefs.aceptarSolicitudes) { prefs.aceptarSolicitudes = it; ServicioRemoto.actualizar(this@Ajustes) }
        line("Si lo desactivás, el teléfono responde «no acepta solicitudes».")
        toggle("Permitir control (toques y teclado)", prefs.permitirControl) { prefs.permitirControl = it }
        toggle("Compartir portapapeles", prefs.permitirPortapapeles) { prefs.permitirPortapapeles = it }
        lateinit var startup: Switch
        fun enableStartup(enabled: Boolean) {
            startup.isEnabled = enabled
            startup.alpha = if (enabled) 1f else 0.5f
        }
        toggle("Disponible con la app cerrada", prefs.segundoPlano) { enabled ->
            prefs.segundoPlano = enabled
            enableStartup(enabled)
            ServicioRemoto.actualizar(this@Ajustes)
        }
        line("Mientras espera solicitudes, Kairos Remote deja una notificación fija.")
        startup = toggle("Iniciar con el teléfono", prefs.iniciarConTelefono) { prefs.iniciarConTelefono = it }
        enableStartup(prefs.segundoPlano)
    }

    private fun LinearLayout.status(label: String): TextView {
        val row = LinearLayout(this@Ajustes).apply {
            gravity = Gravity.CENTER_VERTICAL
            setPadding(0, dp(10), 0, 0)
        }
        addView(row, MATCH_PARENT, WRAP_CONTENT)
        val title = row.line(label, 16, Color.WHITE)
        val config = resources.configuration
        if (config.screenWidthDp < 340 || config.fontScale > 1.3f) {
            row.orientation = LinearLayout.VERTICAL
        } else {
            title.layoutParams = LinearLayout.LayoutParams(0, WRAP_CONTENT, 1f).apply { marginEnd = dp(8) }
        }
        return row.line("")
    }

    private fun TextView.indicate(active: Boolean, inactive: String = "Falta") {
        text = if (active) "Activado" else inactive
        setTextColor(if (active) accent else amber)
    }

    private fun LinearLayout.permissions() = with(card("Permisos del teléfono")) {
        accessibility = status("Complemento de control")
        // Entrada 040: la accesibilidad vive en otro APK para que Play Protect no bloquee esta app.
        line("Sin el complemento «Kairos Remote Control», el técnico puede ver la pantalla, pero no tocarla. " +
            "Se baja aparte desde Descargas. Play Protect puede advertir al instalarlo porque usa accesibilidad.")
        accessibilityButton = action("") {
            if (Complemento.instalado(this@Ajustes)) openSettings(Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS))
            else openSettings(Intent(Intent.ACTION_VIEW, Uri.parse(Complemento.DESCARGA)))
        }

        notifications = status("Notificaciones")
        line("Los avisos de solicitudes llegan por notificación.")
        notificationButton = action("Pedir permiso") {
            if (Build.VERSION.SDK_INT >= 33) {
                if (canNotify() || notificationDenied) {
                    openSettings(Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS)
                        .putExtra(Settings.EXTRA_APP_PACKAGE, packageName))
                } else {
                    requestPermissions(arrayOf(Manifest.permission.POST_NOTIFICATIONS), NOTIFICATION_REQUEST)
                }
            }
        }
        if (Build.VERSION.SDK_INT < 33) notificationButton.visibility = View.GONE

        battery = status("Batería sin restricciones")
        line("Evitá que Android corte la conexión en segundo plano para ahorrar batería.")
        action("Abrir ajustes") {
            val general = Intent(Settings.ACTION_IGNORE_BATTERY_OPTIMIZATION_SETTINGS)
            if (unrestricted()) openSettings(general)
            else openSettings(Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS,
                Uri.parse("package:$packageName")), general)
        }
    }

    private fun canNotify() = Build.VERSION.SDK_INT < 33 ||
        checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED

    private fun unrestricted() = getSystemService(PowerManager::class.java).isIgnoringBatteryOptimizations(packageName)

    private fun refreshPermissions() {
        val instalado = Complemento.instalado(this)
        accessibility.indicate(Complemento.activo(this), if (instalado) "Falta activarlo" else "No instalado")
        accessibilityButton.text = if (instalado) "Activar en Accesibilidad" else "Descargar complemento"
        val allowed = canNotify()
        notifications.indicate(allowed)
        notificationButton.text = if (allowed || notificationDenied) "Abrir ajustes" else "Pedir permiso"
        battery.indicate(unrestricted())
    }

    override fun onRequestPermissionsResult(code: Int, permissions: Array<out String>, results: IntArray) {
        super.onRequestPermissionsResult(code, permissions, results)
        if (code == NOTIFICATION_REQUEST && Build.VERSION.SDK_INT >= 33) {
            notificationDenied = results.isNotEmpty() && !canNotify() &&
                !shouldShowRequestPermissionRationale(Manifest.permission.POST_NOTIFICATIONS)
            refreshPermissions()
        }
    }

    private fun openSettings(vararg intents: Intent) {
        for (intent in intents) {
            try {
                startActivity(intent)
                return
            } catch (_: ActivityNotFoundException) {
                // Algunos fabricantes solo ofrecen la pantalla general.
            } catch (_: SecurityException) {
                // El sistema puede impedir la solicitud directa.
            }
        }
        Toast.makeText(this, "No se pudo abrir esta opción. Revisá los ajustes del teléfono.", Toast.LENGTH_LONG).show()
    }

    private fun LinearLayout.security() = with(card("Seguridad")) {
        access = status("Acceso sin confirmación")
        line("Con la contraseña correcta, el técnico entra sin que nadie toque «Aceptar». " +
            "Android igual te pide confirmar «Iniciar transmisión» en el teléfono en cada sesión.")
        line("Tras 5 contraseñas incorrectas en 10 minutos, el acceso con contraseña se bloquea por 10 minutos.")
        configure = action("") { passwordDialog() }
        remove = action("Quitar contraseña", false) {
            dialog = AlertDialog.Builder(this@Ajustes)
                .setTitle("¿Quitar la contraseña?")
                .setMessage("Se quitará también del panel. Vas a tener que aceptar cada solicitud de asistencia.")
                .setNegativeButton("Cancelar", null)
                .setPositiveButton("Quitar") { _, _ ->
                    if (!prefs.borrarClave()) Toast.makeText(this@Ajustes,
                        "No se pudo quitar la contraseña. Volvé a intentarlo.", Toast.LENGTH_LONG).show()
                    refreshAccess()
                }.show()
        }
    }

    private fun refreshAccess() {
        val configured = prefs.accesoConfigurado
        access.indicate(configured, "Desactivado")
        configure.text = if (configured) "Cambiar contraseña" else "Configurar contraseña"
        remove.visibility = if (configured) View.VISIBLE else View.GONE
    }

    // Enmascará también el último carácter, incluso si Android permite mostrarlo unos instantes.
    private object Mask : PasswordTransformationMethod() {
        override fun getTransformation(source: CharSequence, view: View) = object : CharSequence {
            override val length get() = source.length
            override fun get(index: Int) = '•'
            override fun subSequence(startIndex: Int, endIndex: Int) = "•".repeat(endIndex - startIndex)
            override fun toString() = "•".repeat(length)
        }
    }

    private fun LinearLayout.passwordField(label: String) = EditText(this@Ajustes).apply {
        hint = label
        setTextColor(Color.WHITE)
        setHintTextColor(secondary)
        isSingleLine = true
        inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_PASSWORD
        transformationMethod = Mask
        isSaveEnabled = false
        if (Build.VERSION.SDK_INT >= 26) importantForAutofill = View.IMPORTANT_FOR_AUTOFILL_NO
    }.also { addView(it, MATCH_PARENT, WRAP_CONTENT) }

    private fun passwordDialog() {
        val fields = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(20), dp(10), dp(20), 0)
        }
        val rules = "Usá al menos ${Acceso.MIN_CARACTERES} caracteres y hasta ${Acceso.MAX_BYTES} bytes en UTF-8, sin caracteres de control."
        fields.line(rules)
        fields.line("Se guarda cifrada en el panel de Kairos Remote para el personal autorizado.")
        val first = fields.passwordField("Nueva contraseña")
        val repeat = fields.passwordField("Repetí la contraseña")
        val error = fields.line("", 14, amber).apply {
            visibility = View.GONE
            accessibilityLiveRegion = View.ACCESSIBILITY_LIVE_REGION_POLITE
        }
        val prompt = AlertDialog.Builder(this)
            .setTitle(configure.text)
            .setView(ScrollView(this).apply { addView(fields) })
            .setNegativeButton("Cancelar", null)
            .setPositiveButton("Guardar", null)
            .create()
        dialog = prompt
        prompt.window?.addFlags(WindowManager.LayoutParams.FLAG_SECURE)
        prompt.setOnDismissListener {
            first.text.clear()
            repeat.text.clear()
            dialog = null
        }
        prompt.show()
        val save = prompt.getButton(AlertDialog.BUTTON_POSITIVE)
        fun setEditing(enabled: Boolean) {
            save.isEnabled = enabled
            first.isEnabled = enabled
            repeat.isEnabled = enabled
            prompt.setCancelable(enabled)
            prompt.getButton(AlertDialog.BUTTON_NEGATIVE).isEnabled = enabled
        }
        fun showError(message: String) {
            error.text = message
            error.visibility = View.VISIBLE
        }
        save.setOnClickListener {
            val password = first.text.toString()
            if (!Acceso.claveValida(password)) {
                return@setOnClickListener showError(rules)
            }
            if (password != repeat.text.toString()) {
                return@setOnClickListener showError("Las contraseñas no coinciden. Revisalas.")
            }
            error.visibility = View.GONE
            setEditing(false)
            // El almacén de claves y la escritura en disco pueden demorar.
            Thread {
                val saved = prefs.guardarClave(password)
                runOnUiThread {
                    if (!prompt.isShowing || isDestroyed) return@runOnUiThread
                    if (saved) {
                        prompt.dismiss()
                        refreshAccess()
                    } else {
                        setEditing(true)
                        showError("No se pudo guardar la contraseña en el teléfono. Volvé a intentarlo.")
                    }
                }
            }.start()
        }
    }

    override fun onDestroy() {
        dialog?.dismiss()
        super.onDestroy()
    }

    private fun LinearLayout.choices(labels: List<String>, selected: Int, horizontal: Boolean = false,
                                    choose: (Int) -> Unit) {
        val group = RadioGroup(this@Ajustes).apply {
            orientation = if (horizontal) LinearLayout.HORIZONTAL else LinearLayout.VERTICAL
        }
        labels.forEachIndexed { index, label ->
            val button = RadioButton(this@Ajustes).apply {
                id = View.generateViewId()
                text = label
                textSize = 16f
                minHeight = dp(48)
                setTextColor(Color.WHITE)
                buttonTintList = checkedColors(accent, secondary)
            }
            group.addView(button, if (horizontal) RadioGroup.LayoutParams(0, WRAP_CONTENT, 1f)
                else RadioGroup.LayoutParams(MATCH_PARENT, WRAP_CONTENT))
            if (index == selected) group.check(button.id)
        }
        group.setOnCheckedChangeListener { _, id ->
            val index = group.indexOfChild(group.findViewById<RadioButton>(id))
            if (index in labels.indices) choose(index)
        }
        addView(group, MATCH_PARENT, WRAP_CONTENT)
    }

    private fun LinearLayout.performance() = with(card("Rendimiento")) {
        line("Calidad", 16, Color.WHITE)
        line("Lado mayor de la pantalla compartida, en píxeles.")
        choices(Preferencias.CALIDADES.map { "${it.nombre} · ${it.ladoMayor} px" }, prefs.calidad) {
            prefs.calidad = it
        }
        line("Cuadros por segundo", 16, Color.WHITE)
        val config = resources.configuration
        choices(Preferencias.FPS.map { it.toString() }, Preferencias.FPS.indexOf(prefs.fps),
            horizontal = config.screenWidthDp >= 360 && config.fontScale <= 1.2f) {
            prefs.fps = Preferencias.FPS[it]
        }
        line("Los cambios se aplican la próxima vez que compartas tu pantalla. " +
            "Más calidad y más cuadros por segundo consumen más datos y batería.")
    }

    private companion object {
        const val NOTIFICATION_REQUEST = 1
    }
}
