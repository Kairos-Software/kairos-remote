// Complemento «Kairos Remote Control» (entrada 040): puente entre la app Kairos Remote y el servicio
// de accesibilidad de este APK, más una pantalla que explica cómo activarlo.
//
// ServicioControl está protegido con el permiso ar.com.grupokairos.remote.permission.CONTROL, de nivel
// «firma»: solo una app firmada con la misma clave (la app Kairos Remote) puede conectarse.
//   what 1 (acción): data["a"] = acción en texto (CodigoAccion). Si es Copiar o Cortar y hay texto
//                    seleccionado, responde what 3 con data["texto"] por replyTo.
//   what 2 (estado): responde what 2 con arg1 = 1 si la accesibilidad está activa.
package ar.com.grupokairos.remote.control

import android.app.Activity
import android.app.Service
import android.content.Intent
import android.graphics.Color
import android.graphics.drawable.GradientDrawable
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.IBinder
import android.os.Looper
import android.os.Message
import android.os.Messenger
import android.provider.Settings
import android.widget.Button
import android.widget.LinearLayout
import android.widget.ScrollView
import android.widget.TextView
import ar.com.grupokairos.remote.CodigoAccion

class ServicioControl : Service() {
    private val mensajero = Messenger(object : Handler(Looper.getMainLooper()) {
        override fun handleMessage(m: Message) {
            val respuesta = m.replyTo
            when (m.what) {
                1 -> {
                    val texto = runCatching { m.data?.getString("a") }.getOrNull() ?: return
                    val accion = CodigoAccion.decodificar(texto) ?: return
                    Accesibilidad.instancia?.ejecutar(accion) { seleccionado ->
                        runCatching {
                            respuesta?.send(Message.obtain(null, 3).apply {
                                data = Bundle().apply { putString("texto", seleccionado.take(262144)) }
                            })
                        }
                    }
                }
                2 -> runCatching {
                    respuesta?.send(Message.obtain(null, 2, if (Accesibilidad.activo(this@ServicioControl)) 1 else 0, 0))
                }
            }
        }
    })

    override fun onBind(intent: Intent?): IBinder = mensajero.binder
}

/** Pantalla del complemento: estado y pasos para activarlo. */
class Inicio : Activity() {
    private lateinit var estado: TextView
    private fun dp(n: Int) = (n * resources.displayMetrics.density).toInt()

    override fun onCreate(s: Bundle?) {
        super.onCreate(s)
        val col = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            setPadding(dp(22), dp(36), dp(22), dp(36))
        }
        fun texto(t: String, tam: Float, color: String) = TextView(this).apply {
            text = t; textSize = tam; setTextColor(Color.parseColor("#$color")); setPadding(0, dp(8), 0, dp(8))
        }.also { col.addView(it) }
        fun boton(t: String, accion: () -> Unit) = Button(this).apply {
            text = t; isAllCaps = false; setTextColor(Color.parseColor("#071426"))
            background = GradientDrawable().apply { setColor(Color.parseColor("#51E4FA")); cornerRadius = dp(14).toFloat() }
            setOnClickListener { runCatching { accion() } }
        }.also { col.addView(it, LinearLayout.LayoutParams(-1, dp(52)).apply { topMargin = dp(12) }) }

        texto("KAIROS REMOTE", 12f, "51E4FA")
        texto("Control del teléfono", 26f, "FFFFFF")
        texto("Este complemento permite que, durante una sesión que aceptaste en Kairos Remote, el técnico toque " +
            "la pantalla y escriba en este teléfono. Sin él, igual pueden ver la pantalla.", 15f, "B7CDE1")
        estado = texto("", 16f, "FFFFFF")
        texto("1. Tocá «Abrir Accesibilidad», buscá «Kairos Remote Control» y activalo.", 15f, "B7CDE1")
        if (Build.VERSION.SDK_INT >= 33) texto("Si Android dice «Configuración restringida»: tocá «Información de la app», " +
            "el menú ⋮ y «Permitir configuración restringida». Después repetí el paso 1.", 15f, "B7CDE1")
        boton("Abrir Accesibilidad") { startActivity(Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS)) }
        if (Build.VERSION.SDK_INT >= 33) boton("Información de la app") {
            startActivity(Intent(Settings.ACTION_APPLICATION_DETAILS_SETTINGS, Uri.parse("package:$packageName")))
        }
        setContentView(ScrollView(this).apply { setBackgroundColor(Color.parseColor("#071426")); addView(col) })
    }

    override fun onResume() {
        super.onResume()
        val activo = Accesibilidad.activo(this)
        estado.text = if (activo) "●  Activado: listo para que te controlen en una sesión." else "●  Todavía no está activado."
        estado.setTextColor(Color.parseColor(if (activo) "#51E4FA" else "#FFB547"))
    }
}
