// Llamadas al panel web desde la app (entrada 039): autenticar al usuario con la cuenta del panel.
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
    fun <T> solicitar(ruta: String, cuerpo: JSONObject, leer: (HttpsURLConnection) -> T): T {
        val c = URL(BASE + ruta).openConnection() as HttpsURLConnection
        try {
            c.connectTimeout = 8000; c.readTimeout = 8000; c.instanceFollowRedirects = false
            c.requestMethod = "POST"; c.doOutput = true
            val token = tokenDispositivo()
            c.setRequestProperty("Authorization", "Bearer " + token.joinToString("") { "%02x".format(it) })
            token.fill(0)
            c.setRequestProperty("Content-Type", "application/json")
            c.outputStream.use { it.write(cuerpo.toString().toByteArray()) }
            return leer(c)
        } finally {
            c.disconnect()
        }
    }

    fun post(ruta: String, cuerpo: JSONObject): Respuesta =
        solicitar(ruta, cuerpo) { c ->
            val estado = c.responseCode
            val flujo = if (estado in 200..299) c.inputStream else c.errorStream
            // Las 500 filas de equipos pueden superar 64 KiB. Nunca truncar un JSON.
            val limite = if (ruta == "equipos") 4 * 1024 * 1024 else 65536
            val texto = flujo?.bufferedReader(Charsets.UTF_8)?.use { input ->
                val buf = CharArray(8192)
                buildString {
                    while (true) {
                        val n = input.read(buf)
                        if (n < 0) break
                        require(length + n <= limite)
                        append(buf, 0, n)
                    }
                }
            }
            Respuesta(estado, texto?.let { runCatching { JSONObject(it) }.getOrNull() })
        }

    fun equipos(): List<Equipo> {
        val json = respuestaEquipos("equipos", JSONObject().put("version", 2))
        val filas = json.getJSONArray("equipos")
        require(filas.length() <= 500)
        return Equipo.leer(json.get("version"), List(filas.length()) { i ->
            val fila = filas.getJSONObject(i)
            fila.keys().asSequence().associateWith { clave -> fila.get(clave).takeUnless { it === JSONObject.NULL } }
        })
    }

    fun respuestaEquipos(ruta: String, cuerpo: JSONObject): JSONObject {
        val r = post(ruta, cuerpo)
        if (r.estado == 200) return requireNotNull(r.json)
        throw ErrorCuenta(when {
            r.json?.optString("error") == "sin_cuenta" -> "Iniciá sesión de nuevo en Ajustes."
            r.estado == 403 -> "Tu cuenta no tiene permiso para esta acción."
            r.estado == 404 -> "El equipo no existe o no está disponible."
            r.estado == 409 -> "El equipo ya pertenece a otra cuenta."
            else -> textoError(r)
        })
    }

    class ErrorCuenta(mensaje: String) : Exception(mensaje)

    /** Texto para la persona según la respuesta de vincular. */
    fun textoError(r: Respuesta?): String = when (r?.estado) {
        null -> "Sin conexión con el panel. Revisá internet y probá de nuevo."
        403 -> "Usuario o contraseña incorrectos, o la cuenta está desactivada."
        429 -> "Demasiados intentos. Esperá unos minutos."
        401 -> "Este dispositivo todavía no está registrado en el panel."
        else -> "El panel respondió con un error (${r.estado}). Probá más tarde."
    }
}
