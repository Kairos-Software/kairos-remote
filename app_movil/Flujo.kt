package ar.com.grupokairos.remote

/** Control de la entrada 048. El reloj es monótono, en ms. El hilo de red confirma
 * y el de MediaCodec consulta la ventana sin retener el candado durante la espera. */
class ControlTasa(private val elegida: Int, inicio: Long) {
    init { require(elegida in 1..100_000 && inicio >= 0) }

    private class Envio(val numero: Long, val instante: Long, val bytes: Int)
    private val pendientes = ArrayDeque<Envio>()
    private var ultimo = -1L
    private var progreso = inicio
    private var evaluacion = inicio
    private var minimoDesde = inicio
    private var minimo = Long.MAX_VALUE
    private var nuevoMinimo = Long.MAX_VALUE
    private var suma = 0L
    private var muestras = 0
    private var entregados = 0L
    private var libres = 0
    private var bloqueado = 0L
    private var pausa: Long? = null
    var kbps = elegida
        private set

    enum class Paso { ENVIAR, ESPERAR, RECUPERAR }

    @Synchronized fun paso(ahora: Long): Paso {
        val plazo = if (minimo == Long.MAX_VALUE) 220L else minOf(900L, minimo + 220)
        val paso = when {
            pendientes.isNotEmpty() && ahora - progreso >= 4000 -> {
                // Las referencias pueden haberse perdido. Un solo reinicio por vencimiento.
                pendientes.clear()
                Paso.RECUPERAR
            }
            pendientes.size < 2 -> Paso.ENVIAR
            pendientes.size < 8 && ahora - pendientes.first().instante < plazo -> Paso.ENVIAR
            else -> Paso.ESPERAR
        }
        if (paso == Paso.ESPERAR) {
            if (pausa == null) pausa = ahora
        } else {
            pausa?.let { bloqueado += ahora - it }
            pausa = null
        }
        return paso
    }

    @Synchronized fun enviado(numero: Long, ahora: Long, bytes: Int) {
        require(numero > ultimo && ahora >= 0 && bytes > 0 && pendientes.size < 8)
        if (pendientes.isEmpty()) progreso = ahora
        pendientes.addLast(Envio(numero, ahora, bytes))
        ultimo = numero
    }

    @Synchronized fun acuse(numero: Long, ahora: Long) {
        val envio = pendientes.firstOrNull { it.numero == numero } ?: return
        val retardo = ahora - envio.instante
        if (retardo !in 0L..60_000L) return
        while (pendientes.isNotEmpty() && pendientes.first().numero <= numero)
            entregados += pendientes.removeFirst().bytes
        progreso = ahora
        minimo = minOf(minimo, retardo)
        nuevoMinimo = minOf(nuevoMinimo, retardo)
        suma += retardo
        muestras++
    }

    @Synchronized fun evaluar(ahora: Long): Int {
        val periodo = ahora - evaluacion
        if (periodo < 1000) return kbps
        pausa?.let { bloqueado += ahora - it; pausa = ahora }
        if (muestras > 0) {
            val cola = suma / muestras - minimo
            val entrega = entregados * 8 / periodo
            if (cola > 180 || (bloqueado > periodo / 2 && cola > 70)) {
                kbps = maxOf(1000L, entrega * 9 / 10, kbps * 85L / 100).coerceAtMost(kbps.toLong()).toInt()
                libres = 0
            } else if (cola < 70 && ++libres >= 2) {
                kbps = minOf(elegida, kbps + maxOf(250, kbps / 10))
                libres = 0
            }
        }
        if (ahora - minimoDesde >= 10_000) {
            if (nuevoMinimo != Long.MAX_VALUE) minimo = minOf(nuevoMinimo, minimo + 20)
            nuevoMinimo = Long.MAX_VALUE
            minimoDesde = ahora
        }
        entregados = 0
        muestras = 0
        suma = 0
        bloqueado = 0
        evaluacion = ahora
        return kbps
    }
}
