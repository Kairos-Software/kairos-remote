// Complemento «Kairos Remote Control» (entradas 038 y 040). Android no deja que una app común toque
// la pantalla de otras: hace falta un servicio de accesibilidad que la persona activa a mano en
// Ajustes → Accesibilidad → Kairos Remote Control. Con él se simulan toques y desplazamientos
// (dispatchGesture, Android 7+), se usan Atrás, Inicio y Recientes, y se edita el campo con foco.
// Vive en un APK aparte porque Play Protect bloquea la instalación de apps con accesibilidad que no
// vienen de Play: así la app principal se instala sin bloqueo. Solo recibe acciones de la app
// Kairos Remote (ServicioControl, con permiso de firma), que las manda durante una sesión aceptada
// con permiso de control.
package ar.com.grupokairos.remote.control

import ar.com.grupokairos.remote.Accion
import ar.com.grupokairos.remote.Edicion

import android.accessibilityservice.AccessibilityService
import android.accessibilityservice.GestureDescription
import android.content.ComponentName
import android.content.Context
import android.graphics.Path
import android.hardware.display.DisplayManager
import android.os.Build
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.provider.Settings
import android.util.DisplayMetrics
import android.view.Display
import android.view.accessibility.AccessibilityEvent
import android.view.accessibility.AccessibilityNodeInfo

class Accesibilidad : AccessibilityService() {
    private val principal = Handler(Looper.getMainLooper())
    private var ruedaPendiente = 0f
    private var ruedaX = 0f
    private var ruedaY = 0f

    override fun onServiceConnected() { instancia = this }
    override fun onUnbind(intent: android.content.Intent?): Boolean { if (instancia === this) instancia = null; return false }
    override fun onDestroy() { if (instancia === this) instancia = null; super.onDestroy() }
    override fun onAccessibilityEvent(event: AccessibilityEvent?) {}
    override fun onInterrupt() {}

    /** Desde cualquier hilo: la acción se ejecuta en el principal. [alCopiar] recibe lo seleccionado. */
    fun ejecutar(a: Accion, alCopiar: (String) -> Unit) { principal.post { runCatching { aplicar(a, alCopiar) } } }

    private fun pantalla(): Pair<Float, Float> {
        val m = DisplayMetrics()
        @Suppress("DEPRECATION")
        getSystemService(DisplayManager::class.java).getDisplay(Display.DEFAULT_DISPLAY).getRealMetrics(m)
        return m.widthPixels.toFloat() to m.heightPixels.toFloat()
    }

    private fun aplicar(a: Accion, alCopiar: (String) -> Unit) {
        val (w, h) = pantalla()
        fun px(x: Float) = (x * w).coerceIn(0f, w - 1)
        fun py(y: Float) = (y * h).coerceIn(0f, h - 1)
        when (a) {
            is Accion.Toque -> gesto(Path().apply { moveTo(px(a.x), py(a.y)) }, 60)
            is Accion.ToqueLargo -> gesto(Path().apply { moveTo(px(a.x), py(a.y)) }, 900)
            is Accion.Deslizar -> gesto(Path().apply {
                a.puntos.forEachIndexed { i, (x, y) -> if (i == 0) moveTo(px(x), py(y)) else lineTo(px(x), py(y)) }
            }, a.duracionMs)
            is Accion.Rueda -> {
                // Las muescas seguidas se juntan en un solo deslizamiento cada 120 ms.
                val antes = ruedaPendiente
                ruedaPendiente += a.muescas
                ruedaX = a.x
                ruedaY = a.y
                if (antes == 0f) principal.postDelayed({ rueda(w, h) }, 120)
            }
            Accion.Atras -> performGlobalAction(GLOBAL_ACTION_BACK)
            Accion.Inicio -> performGlobalAction(GLOBAL_ACTION_HOME)
            Accion.Recientes -> performGlobalAction(GLOBAL_ACTION_RECENTS)
            is Accion.Texto -> editar { t, i, f -> Edicion.insertar(t, i, f, a.texto) }
            Accion.Borrar -> editar(Edicion::borrarAtras)
            Accion.Suprimir -> editar(Edicion::borrarAdelante)
            Accion.Enter -> enter()
            is Accion.Cursor -> campo()?.let { n ->
                val t = textoDe(n)
                val p = (if (n.textSelectionStart < 0) t.length else if (a.pasos < 0) minOf(n.textSelectionStart, n.textSelectionEnd)
                    else maxOf(n.textSelectionStart, n.textSelectionEnd)) + a.pasos
                seleccionar(n, p.coerceIn(0, t.length))
            }
            Accion.CursorInicio -> campo()?.let { seleccionar(it, 0) }
            Accion.CursorFin -> campo()?.let { seleccionar(it, textoDe(it).length) }
            Accion.SeleccionarTodo -> campo()?.let { n ->
                n.performAction(AccessibilityNodeInfo.ACTION_SET_SELECTION, Bundle().apply {
                    putInt(AccessibilityNodeInfo.ACTION_ARGUMENT_SELECTION_START_INT, 0)
                    putInt(AccessibilityNodeInfo.ACTION_ARGUMENT_SELECTION_END_INT, textoDe(n).length)
                })
            }
            Accion.Copiar, Accion.Cortar -> campo()?.let { n ->
                // Lo seleccionado va directo al portapapeles del técnico: Android no deja leer el
                // portapapeles del teléfono desde segundo plano.
                val sel = Edicion.seleccionado(textoDe(n), n.textSelectionStart, n.textSelectionEnd)
                if (sel.isNotEmpty()) alCopiar(sel)
                n.performAction(if (a == Accion.Copiar) AccessibilityNodeInfo.ACTION_COPY else AccessibilityNodeInfo.ACTION_CUT)
            }
            Accion.Pegar -> campo()?.performAction(AccessibilityNodeInfo.ACTION_PASTE)
        }
    }

    private fun rueda(w: Float, h: Float) {
        val m = ruedaPendiente.coerceIn(-10f, 10f)
        ruedaPendiente = 0f
        if (m == 0f) return
        val x = (ruedaX * w).coerceIn(1f, w - 2)
        val y0 = (ruedaY * h).coerceIn(h * 0.15f, h * 0.85f)
        // Rueda hacia arriba: el dedo baja (el contenido sube), como en la PC.
        val y1 = (y0 + m * h * 0.12f).coerceIn(h * 0.05f, h * 0.95f)
        gesto(Path().apply { moveTo(x, y0); lineTo(x, y1) }, 180)
    }

    private fun gesto(p: Path, ms: Long) {
        val d = ms.coerceIn(1L, GestureDescription.getMaxGestureDuration())
        dispatchGesture(GestureDescription.Builder().addStroke(GestureDescription.StrokeDescription(p, 0, d)).build(), null, null)
    }

    private fun campo(): AccessibilityNodeInfo? =
        rootInActiveWindow?.findFocus(AccessibilityNodeInfo.FOCUS_INPUT)?.takeIf { it.isEditable }

    private fun textoDe(n: AccessibilityNodeInfo): String {
        if (Build.VERSION.SDK_INT >= 26 && n.isShowingHintText) return ""
        return n.text?.toString() ?: ""
    }

    private fun editar(cambio: (String, Int, Int) -> Pair<String, Int>) {
        val n = campo() ?: return
        val (nuevo, cursor) = cambio(textoDe(n), n.textSelectionStart, n.textSelectionEnd)
        n.performAction(AccessibilityNodeInfo.ACTION_SET_TEXT, Bundle().apply {
            putCharSequence(AccessibilityNodeInfo.ACTION_ARGUMENT_SET_TEXT_CHARSEQUENCE, nuevo)
        })
        seleccionar(n, cursor)
    }

    private fun seleccionar(n: AccessibilityNodeInfo, p: Int) {
        n.performAction(AccessibilityNodeInfo.ACTION_SET_SELECTION, Bundle().apply {
            putInt(AccessibilityNodeInfo.ACTION_ARGUMENT_SELECTION_START_INT, p)
            putInt(AccessibilityNodeInfo.ACTION_ARGUMENT_SELECTION_END_INT, p)
        })
    }

    private fun enter() {
        val n = campo() ?: return
        if (Build.VERSION.SDK_INT >= 30 &&
            n.actionList.any { it.id == AccessibilityNodeInfo.AccessibilityAction.ACTION_IME_ENTER.id }) {
            n.performAction(AccessibilityNodeInfo.AccessibilityAction.ACTION_IME_ENTER.id)
        } else if (n.isMultiLine) editar { t, i, f -> Edicion.insertar(t, i, f, "\n") }
    }

    companion object {
        @Volatile var instancia: Accesibilidad? = null
            private set

        /** El servicio está activado en los ajustes de accesibilidad de Android. */
        fun activo(contexto: Context): Boolean {
            if (instancia != null) return true
            val nombre = ComponentName(contexto, Accesibilidad::class.java).flattenToString()
            val lista = Settings.Secure.getString(contexto.contentResolver, Settings.Secure.ENABLED_ACCESSIBILITY_SERVICES) ?: return false
            return lista.split(':').any { it.equals(nombre, ignoreCase = true) }
        }
    }
}
