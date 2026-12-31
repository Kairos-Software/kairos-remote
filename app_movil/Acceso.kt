// Acceso sin confirmación del lado del teléfono asistido (entrada 038), con las mismas reglas que
// la app de Windows (motor/PROTOCOLO.md): comparación en tiempo constante y bloqueo de 10 minutos
// tras 5 fallos en 10 minutos. Sin nada de Android: se prueba en la PC (app_movil/pruebas).
package ar.com.grupokairos.remote

object Acceso {
    const val MIN_CARACTERES = 8
    const val MAX_BYTES = 128

    private fun admisible(clave: String) = clave.length <= MAX_BYTES &&
        clave.none { it.isISOControl() } && Charsets.UTF_8.newEncoder().canEncode(clave) &&
        clave.toByteArray(Charsets.UTF_8).size <= MAX_BYTES

    fun claveValida(clave: String) =
        admisible(clave) && clave.codePointCount(0, clave.length) >= MIN_CARACTERES

    /** Solo el borrado admite una contraseña vacía. El JSON lo serializa JSONObject. */
    fun pedido(clave: String): Map<String, String> {
        require(clave.isEmpty() || claveValida(clave))
        return mapOf("clave" to clave)
    }

    fun confirmado(estado: Int, enviado: String?, actual: String?) =
        (estado == 200 || estado == 403) && enviado == actual

    /** Compara dos pruebas sin cortar en la primera diferencia. */
    fun iguales(a: ByteArray, b: ByteArray): Boolean {
        if (a.size != b.size) return false
        var d = 0
        for (i in a.indices) d = d or (a[i].toInt() xor b[i].toInt())
        return d == 0
    }

    /** Fallos recientes. [reloj] en milisegundos (se reemplaza en las pruebas). */
    class Intentos(private val reloj: () -> Long = System::currentTimeMillis) {
        private val fallos = ArrayDeque<Long>()
        private var bloqueadoHasta = 0L

        @Synchronized fun bloqueado(): Boolean = reloj() < bloqueadoHasta

        @Synchronized fun fallo() {
            val ahora = reloj()
            while (fallos.isNotEmpty() && ahora - fallos.first() >= VENTANA_MS) fallos.removeFirst()
            fallos.addLast(ahora)
            if (fallos.size >= MAX_FALLOS) {
                bloqueadoHasta = ahora + BLOQUEO_MS
                fallos.clear()
            }
        }

        @Synchronized fun acierto() { fallos.clear() }

        companion object {
            const val MAX_FALLOS = 5
            const val VENTANA_MS = 10 * 60_000L
            const val BLOQUEO_MS = 10 * 60_000L
        }
    }
}
