// Solicitud de asistencia en el teléfono (entrada 038): la persona ve quién pide entrar y elige
// Aceptar, Solo ver o Rechazar. Después Android muestra su propia ventana para confirmar la
// captura de pantalla («Iniciar transmisión» / «Iniciar ahora»), que ninguna app puede saltear.
// Con la contraseña de acceso correcta no se pregunta: se pasa directo a la ventana de Android.
package ar.com.grupokairos.remote

import android.app.Activity
import android.content.Intent
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.media.projection.MediaProjectionConfig
import android.media.projection.MediaProjectionManager
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.provider.Settings
import android.view.Gravity
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import android.widget.Toast

class Compartir : Activity() {
    private val reloj = Handler(Looper.getMainLooper())
    private var esperandoAndroid = false
    private var respondida = false
    private var permisosElegidos = Protocolo.PERM_VER
    private var vence = 0L
    private lateinit var cuenta: TextView
    private val alCambiar: () -> Unit = { revisar() }
    private val tic = object : Runnable {
        override fun run() {
            val s = ((vence - System.currentTimeMillis()) / 1000).coerceAtLeast(0)
            if (::cuenta.isInitialized && !esperandoAndroid) cuenta.text = "La solicitud vence en $s s"
            reloj.postDelayed(this, 1000)
        }
    }

    private fun dp(n: Int) = (n * resources.displayMetrics.density).toInt()
    private fun color(hex: String) = Color.parseColor("#$hex")
    private fun fondo(tono: String) = GradientDrawable().apply {
        setColor(color(tono)); cornerRadius = dp(14).toFloat(); setStroke(dp(1), color("244664"))
    }

    override fun onCreate(estado: Bundle?) {
        super.onCreate(estado)
        val p = Sesiones.pendiente
        if (p == null) { finish(); return }
        vence = p.llegada + ESPERA_MS
        if (Build.VERSION.SDK_INT >= 27) { setShowWhenLocked(true); setTurnScreenOn(true) }
        val prefs = Preferencias(this)
        val controla = p.pedidos and Protocolo.PERM_CONTROL != 0 && prefs.permitirControl
        val tarjeta = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL; background = fondo("10243C"); setPadding(dp(22), dp(20), dp(22), dp(22))
        }
        fun texto(t: String, tam: Float, tono: String) = TextView(this).apply {
            text = t; textSize = tam; setTextColor(color(tono)); setPadding(0, dp(6), 0, dp(6))
        }.also { tarjeta.addView(it) }
        fun boton(t: String, tono: String, letra: String, accion: () -> Unit) = Button(this).apply {
            text = t; isAllCaps = false; setTextColor(color(letra)); background = fondo(tono); setOnClickListener { accion() }
        }.also { tarjeta.addView(it, LinearLayout.LayoutParams(-1, dp(52)).apply { topMargin = dp(10) }) }

        texto("SOLICITUD DE ASISTENCIA", 12f, "51E4FA")
        texto(p.tecnico.ifEmpty { "Un técnico" }, 22f, "FFFFFF")
        if (p.conClave) {
            texto("Entró con la contraseña de acceso de este teléfono. Android pide confirmar en su ventana para empezar a compartir la pantalla.", 15f, "B7CDE1")
        } else {
            texto(if (controla) "quiere ver y controlar este teléfono." else "quiere ver la pantalla de este teléfono.", 16f, "B7CDE1")
        }
        if (controla && !Complemento.activo(this)) {
            texto(if (Complemento.instalado(this)) "El complemento de control no está activado en Accesibilidad: podrán ver la pantalla, pero no tocarla."
                else "Falta el complemento «Kairos Remote Control»: podrán ver la pantalla, pero no tocarla.", 14f, "FFB547")
            if (Complemento.instalado(this)) boton("Activar en Accesibilidad", "1A3350", "FFFFFF") {
                runCatching { startActivity(Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS)) }
            }
        }
        cuenta = texto("", 13f, "B7CDE1")
        if (!p.conClave) {
            boton(if (controla) "Aceptar (ver y controlar)" else "Aceptar", "51E4FA", "071426") { elegir(true) }
            if (controla) boton("Solo ver", "1A3350", "FFFFFF") { elegir(false) }
            boton("Rechazar", "3A1622", "FFFFFF") { rechazar() }
        }

        setContentView(ScrollView(this).apply {
            setBackgroundColor(color("E6071426"))
            isFillViewport = true
            addView(LinearLayout(this@Compartir).apply {
                gravity = Gravity.CENTER
                setPadding(dp(18), dp(24), dp(18), dp(24))
                addView(tarjeta, LinearLayout.LayoutParams(minOf(dp(520), resources.displayMetrics.widthPixels - dp(36)), -2))
            })
        })
        cancelarAviso()
        if (p.conClave) elegir(true)
    }

    override fun onStart() { super.onStart(); Sesiones.escuchar(alCambiar); reloj.post(tic); revisar() }
    override fun onStop() { Sesiones.dejar(alCambiar); reloj.removeCallbacks(tic); super.onStop() }

    @Deprecated("Atrás rechaza la solicitud")
    override fun onBackPressed() { if (!esperandoAndroid) rechazar() }

    // La solicitud venció o el técnico la canceló mientras se mostraba.
    private fun revisar() {
        if (!respondida && !esperandoAndroid && Sesiones.pendiente == null) {
            Toast.makeText(this, "La solicitud venció o el técnico la canceló.", Toast.LENGTH_LONG).show()
            finish()
        }
    }

    private fun elegir(conControl: Boolean) {
        val p = Sesiones.pendiente ?: return finish()
        val prefs = Preferencias(this)
        var permisos = Protocolo.PERM_VER
        if (conControl && prefs.permitirControl) permisos = permisos or Protocolo.PERM_CONTROL
        if (conControl && prefs.permitirPortapapeles) permisos = permisos or Protocolo.PERM_PORTAPAPELES
        permisosElegidos = permisos and p.pedidos or Protocolo.PERM_VER
        esperandoAndroid = true
        cuenta.text = "Confirmá en la ventana de Android para empezar."
        val mpm = getSystemService(MediaProjectionManager::class.java)
        // Desde Android 14, pantalla completa (sin la opción de compartir una sola app).
        val pedido = if (Build.VERSION.SDK_INT >= 34)
            mpm.createScreenCaptureIntent(MediaProjectionConfig.createConfigForDefaultDisplay())
        else mpm.createScreenCaptureIntent()
        try {
            @Suppress("DEPRECATION")
            startActivityForResult(pedido, PEDIDO_CAPTURA)
        } catch (e: Exception) {
            Toast.makeText(this, "Android no permitió capturar la pantalla.", Toast.LENGTH_LONG).show()
            rechazar()
        }
    }

    @Deprecated("API de resultado clásica: alcanza para Android 7+ sin bibliotecas")
    override fun onActivityResult(pedido: Int, resultado: Int, datos: Intent?) {
        @Suppress("DEPRECATION")
        super.onActivityResult(pedido, resultado, datos)
        if (pedido != PEDIDO_CAPTURA) return
        respondida = true
        if (resultado == RESULT_OK && datos != null && Sesiones.pendiente != null) {
            runCatching { ServicioRemoto.compartir(this, resultado, datos, permisosElegidos) }
                .onFailure { Sesiones.rechazarPendiente(Protocolo.RECHAZO_RECHAZADA) }
        } else {
            Sesiones.rechazarPendiente(Protocolo.RECHAZO_RECHAZADA)
        }
        finish()
    }

    private fun rechazar() {
        respondida = true
        Sesiones.rechazarPendiente(Protocolo.RECHAZO_RECHAZADA)
        finish()
    }

    private fun cancelarAviso() {
        runCatching { getSystemService(android.app.NotificationManager::class.java).cancel(ServicioRemoto.ID_SOLICITUD) }
    }

    companion object {
        private const val PEDIDO_CAPTURA = 38
        const val ESPERA_MS = 58_000L  // el relay vence la solicitud a los 60 s
    }
}
