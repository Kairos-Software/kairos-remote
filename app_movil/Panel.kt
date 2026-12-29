// Llamadas al panel web desde la app (entrada 039): vincular el dispositivo a una cuenta del panel.
// Contrato en docs/PANEL.md: POST /api/v1/vincular y /api/v1/desvincular, con el mismo token del
// dispositivo que enroll y heartbeat. La contraseña de la cuenta viaja una sola vez por HTTPS y
// nunca se guarda en el teléfono.
package ar.com.grupokairos.remote

import org.json.JSONObject
import java.net.URL
import javax.net.ssl.HttpsURLConnection

object Panel {
    const val BASE = "https://kairosremote.grupokairosarg.com/api/v1/"

    class Respuesta(val estado: Int, val json: JSONObject?)

    /** Hace el POST en el hilo que llama (nunca desde el hilo principal). */
    fun post(ruta: String, cuerpo: JSONObject): Respuesta {
        val c = URL(BASE + ruta).openConnection() as HttpsURLConnection
        try {
            c.connectTimeout = 8000; c.readTimeout = 8000; c.instanceFollowRedirects = false
            c.requestMethod = "POST"; c.doOutput = true
            val token = tokenDispositivo()
            c.setRequestProperty("Authorization", "Bearer " + token.joinToString("") { "%02x".format(it) })
            token.fill(0)
            c.setRequestProperty("Content-Type", "application/json")
            c.outputStream.use { it.write(cuerpo.toString().toByteArray()) }
            val estado = c.responseCode
            val flujo = if (estado in 200..299) c.inputStream else c.errorStream
            val texto = flujo?.bufferedReader()?.use { it.readText().take(65536) }
            return Respuesta(estado, texto?.let { runCatching { JSONObject(it) }.getOrNull() })
        } finally {
            c.disconnect()
        }
    }

    /** Texto para la persona según la respuesta de vincular. */
    fun textoError(r: Respuesta?): String = when (r?.estado) {
        null -> "Sin conexión con el panel. Revisá internet y probá de nuevo."
        403 -> "Usuario o contraseña incorrectos, o la cuenta está desactivada."
        429 -> "Demasiados intentos. Esperá unos minutos."
        401 -> "Este dispositivo todavía no está registrado en el panel."
        else -> "El panel respondió con un error (${r.estado}). Probá más tarde."
    }
}
