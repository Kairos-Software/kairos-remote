// Traducción de los eventos del técnico (INPUT) a acciones de Android (entrada 038).
//
// Android no recibe mouse ni teclado de otra app: el servicio de accesibilidad (control/Accesibilidad.kt, en el complemento)
// simula toques y desplazamientos, usa los botones del sistema (Atrás, Inicio, Recientes) y edita
// el campo de texto con foco. Este archivo decide qué hacer con cada evento y no usa nada de
// Android, así se prueba en la PC (app_movil/pruebas). Reglas en motor/PROTOCOLO.md (entrada 038).
package ar.com.grupokairos.remote

sealed class Accion {
    /** Coordenadas de 0 a 1 sobre la pantalla del teléfono. */
    data class Toque(val x: Float, val y: Float) : Accion()
    data class ToqueLargo(val x: Float, val y: Float) : Accion()
    data class Deslizar(val puntos: List<Pair<Float, Float>>, val duracionMs: Long) : Accion()
    /** [muescas] positivas = rueda hacia arriba (el contenido baja, como en la PC). */
    data class Rueda(val x: Float, val y: Float, val muescas: Float) : Accion()
    object Atras : Accion()
    object Inicio : Accion()
    object Recientes : Accion()
    data class Texto(val texto: String) : Accion()
    object Borrar : Accion()
    object Suprimir : Accion()
    object Enter : Accion()
    /** Mueve el cursor [pasos] caracteres (negativo: a la izquierda). */
    data class Cursor(val pasos: Int) : Accion()
    object CursorInicio : Accion()
    object CursorFin : Accion()
    object SeleccionarTodo : Accion()
    object Copiar : Accion()
    object Cortar : Accion()
    object Pegar : Accion()
}

class Traductor(private val reloj: () -> Long = System::currentTimeMillis) {
    private var apretado = false
    private var inicio = 0L
    private val recorrido = ArrayList<Pair<Float, Float>>()
    // Ctrl y Shift apretados (la repetición automática de Windows manda varios KEY_DOWN seguidos).
    private val modificadores = HashSet<Int>()
    private val ctrl get() = modificadores.any { it == VK_CONTROL || it == VK_LCONTROL || it == VK_RCONTROL }
    private val shift get() = modificadores.any { it == VK_SHIFT || it == VK_LSHIFT || it == VK_RSHIFT }

    fun reiniciar() {
        apretado = false
        recorrido.clear()
        modificadores.clear()
    }

    fun procesar(e: Protocolo.Entrada): Accion? {
        val x = e.x / 65535f
        val y = e.y / 65535f
        return when (e.tipo) {
            Protocolo.EV_MOVER -> { if (apretado) agregar(x, y); null }
            Protocolo.EV_BAJAR -> when (e.boton) {
                Protocolo.BOTON_IZQUIERDO -> {
                    apretado = true
                    inicio = reloj()
                    recorrido.clear()
                    recorrido += x to y
                    null
                }
                Protocolo.BOTON_DERECHO -> Accion.Atras
                else -> null
            }
            Protocolo.EV_SUBIR -> if (e.boton == Protocolo.BOTON_IZQUIERDO && apretado) soltar(x, y) else null
            Protocolo.EV_RUEDA -> Accion.Rueda(x, y, e.rueda / 120f)
            Protocolo.EV_TECLA_ABAJO -> teclaAbajo(e.tecla)
            Protocolo.EV_TECLA_ARRIBA -> { teclaArriba(e.tecla); null }
            Protocolo.EV_TEXTO -> Accion.Texto(e.texto)
            else -> null
        }
    }

    private fun agregar(x: Float, y: Float) {
        val (ux, uy) = recorrido.last()
        // Se guardan solo los movimientos que se notan, con un tope para gestos muy largos.
        if (Math.abs(x - ux) + Math.abs(y - uy) >= PASO_MINIMO && recorrido.size < MAX_PUNTOS) recorrido += x to y
    }

    private fun soltar(x: Float, y: Float): Accion {
        apretado = false
        agregar(x, y)
        val (x0, y0) = recorrido.first()
        val lejos = recorrido.maxOf { (px, py) -> Math.abs(px - x0) + Math.abs(py - y0) }
        val duracion = reloj() - inicio
        val puntos = ArrayList(recorrido)
        recorrido.clear()
        return when {
            lejos < TOLERANCIA_TOQUE -> if (duracion >= TOQUE_LARGO_MS) Accion.ToqueLargo(x0, y0) else Accion.Toque(x0, y0)
            else -> Accion.Deslizar(puntos, duracion.coerceIn(MIN_DESLIZAR_MS, MAX_DESLIZAR_MS))
        }
    }

    private fun teclaAbajo(vk: Int): Accion? {
        when (vk) {
            VK_CONTROL, VK_LCONTROL, VK_RCONTROL, VK_SHIFT, VK_LSHIFT, VK_RSHIFT -> { modificadores += vk; return null }
        }
        if (ctrl) return when (vk) {
            'A'.code -> Accion.SeleccionarTodo
            'C'.code -> Accion.Copiar
            'X'.code -> Accion.Cortar
            'V'.code -> Accion.Pegar
            else -> null
        }
        return when (vk) {
            0x1B, 0xA6 -> Accion.Atras                 // Esc, Navegador atrás
            0x5B, 0x5C, 0xAC -> Accion.Inicio          // Windows, Navegador inicio
            0x5D -> Accion.Recientes                   // Aplicaciones
            0x08 -> Accion.Borrar
            0x2E -> Accion.Suprimir
            0x0D -> Accion.Enter
            0x25 -> Accion.Cursor(-1)
            0x27 -> Accion.Cursor(1)
            0x24 -> Accion.CursorInicio
            0x23 -> Accion.CursorFin
            0x20 -> Accion.Texto(" ")
            // Visores anteriores a la entrada 038 mandan las letras y números como teclas.
            in 'A'.code..'Z'.code -> Accion.Texto(vk.toChar().let { if (shift) it else it.lowercaseChar() }.toString())
            in '0'.code..'9'.code -> if (shift) null else Accion.Texto(vk.toChar().toString())
            else -> null
        }
    }

    private fun teclaArriba(vk: Int) {
        modificadores -= vk
        // Un KEY_UP genérico suelta los dos lados (Windows a veces informa uno y libera el otro).
        if (vk == VK_CONTROL) modificadores.removeAll(setOf(VK_LCONTROL, VK_RCONTROL))
        if (vk == VK_SHIFT) modificadores.removeAll(setOf(VK_LSHIFT, VK_RSHIFT))
    }

    companion object {
        const val TOLERANCIA_TOQUE = 0.02f
        const val PASO_MINIMO = 0.004f
        const val MAX_PUNTOS = 200
        const val TOQUE_LARGO_MS = 500L
        const val MIN_DESLIZAR_MS = 80L
        const val MAX_DESLIZAR_MS = 5000L
        private const val VK_SHIFT = 0x10
        private const val VK_CONTROL = 0x11
        private const val VK_LSHIFT = 0xA0
        private const val VK_RSHIFT = 0xA1
        private const val VK_LCONTROL = 0xA2
        private const val VK_RCONTROL = 0xA3
    }
}

/**
 * Acciones en texto, para pasarlas al complemento de control (entrada 040): la app principal ya no
 * tiene el servicio de accesibilidad, que vive en otro APK (app_movil/control). El complemento
 * vuelve a validar todo lo que recibe.
 */
object CodigoAccion {
    private const val MAX_TEXTO = 64

    fun codificar(a: Accion): String = when (a) {
        is Accion.Toque -> "toque ${a.x} ${a.y}"
        is Accion.ToqueLargo -> "largo ${a.x} ${a.y}"
        is Accion.Deslizar -> "deslizar ${a.duracionMs} " + a.puntos.joinToString(" ") { (x, y) -> "$x $y" }
        is Accion.Rueda -> "rueda ${a.x} ${a.y} ${a.muescas}"
        Accion.Atras -> "atras"
        Accion.Inicio -> "inicio"
        Accion.Recientes -> "recientes"
        is Accion.Texto -> "texto " + a.texto
        Accion.Borrar -> "borrar"
        Accion.Suprimir -> "suprimir"
        Accion.Enter -> "enter"
        is Accion.Cursor -> "cursor ${a.pasos}"
        Accion.CursorInicio -> "cursor-inicio"
        Accion.CursorFin -> "cursor-fin"
        Accion.SeleccionarTodo -> "todo"
        Accion.Copiar -> "copiar"
        Accion.Cortar -> "cortar"
        Accion.Pegar -> "pegar"
    }

    /** null si el texto no es una acción válida. */
    fun decodificar(t: String): Accion? {
        if (t.length > 4096) return null
        if (t.startsWith("texto ")) {
            val texto = t.substring(6)
            return if (texto.isEmpty() || texto.length > MAX_TEXTO) null else Accion.Texto(texto)
        }
        val p = t.split(' ')
        fun f(i: Int): Float? = p.getOrNull(i)?.toFloatOrNull()?.takeIf { it.isFinite() && it in 0f..1f }
        return when (p[0]) {
            "toque" -> if (p.size == 3) f(1)?.let { x -> f(2)?.let { y -> Accion.Toque(x, y) } } else null
            "largo" -> if (p.size == 3) f(1)?.let { x -> f(2)?.let { y -> Accion.ToqueLargo(x, y) } } else null
            "rueda" -> {
                val m = p.getOrNull(3)?.toFloatOrNull()?.takeIf { it.isFinite() && it in -10f..10f && it != 0f }
                if (p.size == 4 && m != null) f(1)?.let { x -> f(2)?.let { y -> Accion.Rueda(x, y, m) } } else null
            }
            "deslizar" -> {
                val d = p.getOrNull(1)?.toLongOrNull()?.takeIf { it in Traductor.MIN_DESLIZAR_MS..Traductor.MAX_DESLIZAR_MS }
                val n = p.size - 2
                if (d == null || n < 4 || n % 2 != 0 || n / 2 > Traductor.MAX_PUNTOS) return null
                val puntos = (0 until n / 2).map { i -> (f(2 + 2 * i) ?: return null) to (f(3 + 2 * i) ?: return null) }
                Accion.Deslizar(puntos, d)
            }
            "cursor" -> p.getOrNull(1)?.toIntOrNull()?.takeIf { p.size == 2 && it in -1000..1000 }?.let { Accion.Cursor(it) }
            else -> if (p.size != 1) null else when (p[0]) {
                "atras" -> Accion.Atras
                "inicio" -> Accion.Inicio
                "recientes" -> Accion.Recientes
                "borrar" -> Accion.Borrar
                "suprimir" -> Accion.Suprimir
                "enter" -> Accion.Enter
                "cursor-inicio" -> Accion.CursorInicio
                "cursor-fin" -> Accion.CursorFin
                "todo" -> Accion.SeleccionarTodo
                "copiar" -> Accion.Copiar
                "cortar" -> Accion.Cortar
                "pegar" -> Accion.Pegar
                else -> null
            }
        }
    }
}

/** Edición del texto de un campo: devuelve el texto nuevo y la posición del cursor. */
object Edicion {
    private fun rango(t: String, ini: Int, fin: Int): Pair<Int, Int> {
        val a = ini.coerceIn(0, t.length)
        val b = fin.coerceIn(0, t.length)
        return minOf(a, b) to maxOf(a, b)
    }

    fun insertar(t: String, ini: Int, fin: Int, nuevo: String): Pair<String, Int> {
        val (a, b) = if (ini < 0) t.length to t.length else rango(t, ini, fin)
        return (t.substring(0, a) + nuevo + t.substring(b)) to (a + nuevo.length)
    }

    fun borrarAtras(t: String, ini: Int, fin: Int): Pair<String, Int> {
        val (a, b) = if (ini < 0) t.length to t.length else rango(t, ini, fin)
        if (a != b) return (t.substring(0, a) + t.substring(b)) to a
        if (a == 0) return t to 0
        val desde = if (a >= 2 && Character.isSurrogatePair(t[a - 2], t[a - 1])) a - 2 else a - 1
        return (t.substring(0, desde) + t.substring(a)) to desde
    }

    fun borrarAdelante(t: String, ini: Int, fin: Int): Pair<String, Int> {
        val (a, b) = if (ini < 0) t.length to t.length else rango(t, ini, fin)
        if (a != b) return (t.substring(0, a) + t.substring(b)) to a
        if (a >= t.length) return t to a
        val hasta = if (a + 1 < t.length && Character.isSurrogatePair(t[a], t[a + 1])) a + 2 else a + 1
        return (t.substring(0, a) + t.substring(hasta)) to a
    }

    fun seleccionado(t: String, ini: Int, fin: Int): String {
        if (ini < 0) return ""
        val (a, b) = rango(t, ini, fin)
        return t.substring(a, b)
    }
}

/** Tamaño de la pantalla que se transmite (Pantalla.kt): lado mayor acotado y múltiplos de 16. */
object Escala {
    fun medida(w: Int, h: Int, ladoMayor: Int): Pair<Int, Int> {
        require(w > 0 && h > 0 && ladoMayor >= 16)
        val f = minOf(1.0, ladoMayor.toDouble() / maxOf(w, h))
        fun a16(v: Double) = maxOf(16, (v.toInt() / 16) * 16)
        return a16(w * f) to a16(h * f)
    }
}
