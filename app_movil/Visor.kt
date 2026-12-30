// Visor de la sesión en Android (entrada 037): pantalla completa en horizontal con la pantalla del
// otro equipo.
//
// Solo ver: se acerca con dos dedos, se mueve arrastrando, doble toque vuelve al tamaño completo y
// un toque muestra u oculta la barra.
// Con control: un toque es un clic, mantener apretado es clic derecho, arrastrar con un dedo es
// arrastrar con el botón izquierdo, y dos dedos acercan (y desplazan si hay zoom, o hacen de rueda si
// no). La barra trae Teclado (teclado del teléfono y teclas especiales), Pegar (manda el
// portapapeles del teléfono y pulsa Ctrl+V), Ocultar y Finalizar.
//
// El video llega en VP8 (app_windows/src/sesion.cpp) y lo decodifica MediaCodec, que Android
// incluye en todos los equipos (es obligatorio desde Android 4.1).
package ar.com.grupokairos.remote

import android.app.Activity
import android.content.ClipboardManager
import android.content.Context
import android.graphics.Color
import android.graphics.Matrix
import android.graphics.SurfaceTexture
import android.graphics.drawable.GradientDrawable
import android.media.MediaCodec
import android.media.MediaFormat
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.os.SystemClock
import android.text.InputType
import android.view.GestureDetector
import android.view.Gravity
import android.view.KeyEvent
import android.view.MotionEvent
import android.view.ScaleGestureDetector
import android.view.Surface
import android.view.TextureView
import android.view.View
import android.view.ViewConfiguration
import android.view.WindowManager
import android.view.inputmethod.BaseInputConnection
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputConnection
import android.view.inputmethod.InputMethodManager
import android.widget.Button
import android.widget.FrameLayout
import android.widget.HorizontalScrollView
import android.widget.LinearLayout
import android.widget.TextView
import android.widget.Toast
import java.util.concurrent.LinkedBlockingDeque
import java.util.concurrent.TimeUnit

class Visor : Activity() {
    private lateinit var lienzo: TextureView
    private lateinit var puntero: View
    private lateinit var datos: TextView
    private var desde = 0L
    private var bytes = 0L
    private var cuadros = 0
    private val medir = object : Runnable {
        override fun run() {
            val ahora = SystemClock.elapsedRealtime()
            val periodo = maxOf(1L, ahora - desde)
            if (videoAncho > 0) {
                val mbps = (bytes * 80 + periodo * 500) / (periodo * 1000)
                val fps = (cuadros * 1000L + periodo / 2) / periodo
                datos.text = "${videoAncho}×$videoAlto · ${mbps / 10},${mbps % 10} Mbps · $fps FPS"
            }
            desde = ahora
            bytes = 0
            cuadros = 0
            principal.postDelayed(this, 1000)
        }
    }

    private lateinit var barra: LinearLayout
    private lateinit var titulo: TextView
    private lateinit var especiales: HorizontalScrollView
    private lateinit var mostrar: Button
    private lateinit var teclado: Teclado
    private lateinit var espera: TextView
    private var decodificador: Decodificador? = null
    private val principal = Handler(Looper.getMainLooper())
    private val alCambiar: () -> Unit = { if (Sesiones.rol != ClienteRelay.Rol.VIENDO) finish() else actualizarBarra() }
    private val cortarEnSegundoPlano = Runnable { Sesiones.terminar() }

    private var videoAncho = 0
    private var videoAlto = 0
    private var zoom = 1f
    private var dx = 0f
    private var dy = 0f

    private fun dp(n: Int) = (n * resources.displayMetrics.density).toInt()

    private fun boton(texto: String, fondo: String, accion: () -> Unit) = Button(this).apply {
        text = texto; isAllCaps = false; setTextColor(Color.WHITE); minWidth = 0; minimumWidth = 0
        background = GradientDrawable().apply { setColor(Color.parseColor(fondo)); cornerRadius = dp(12).toFloat() }
        setPadding(dp(14), 0, dp(14), 0)
        setOnClickListener { accion() }
    }

    private fun LinearLayout.agregar(v: View) =
        addView(v, LinearLayout.LayoutParams(-2, dp(40)).apply { marginStart = dp(6) })

    override fun onCreate(state: Bundle?) {
        super.onCreate(state)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        if (android.os.Build.VERSION.SDK_INT >= 33) {
            onBackInvokedDispatcher.registerOnBackInvokedCallback(
                android.window.OnBackInvokedDispatcher.PRIORITY_DEFAULT) { finalizar() }
        }
        val raiz = FrameLayout(this).apply { setBackgroundColor(Color.BLACK) }
        lienzo = TextureView(this)
        raiz.addView(lienzo, FrameLayout.LayoutParams(-1, -1))
        puntero = object : View(this) {
            private val tinta = android.graphics.Paint(android.graphics.Paint.ANTI_ALIAS_FLAG).apply {
                textSize = dp(22).toFloat()
                textAlign = android.graphics.Paint.Align.CENTER
                strokeWidth = dp(3).toFloat()
            }
            private val flecha = android.graphics.Path().apply {
                moveTo(0f, 0f); lineTo(1f, 19f); lineTo(5f, 15f); lineTo(9f, 22f)
                lineTo(13f, 20f); lineTo(9f, 13f); lineTo(16f, 13f); close()
            }
            override fun onDraw(canvas: android.graphics.Canvas) {
                val cursor = Sesiones.cursor?.takeIf { it.visible } ?: return
                val e = encuadre() ?: return
                canvas.clipRect(e.izquierda, e.arriba, e.izquierda + e.ancho, e.arriba + e.alto)
                canvas.translate(e.izquierda + cursor.x * e.ancho / 65535f, e.arriba + cursor.y * e.alto / 65535f)
                val forma = when (cursor.forma) {
                    1 -> "Ⅰ"; 2 -> "☝"; 3, 4 -> "◷"; 5 -> "+"; 6 -> "↕"; 7 -> "↔"
                    8 -> "⤡"; 9 -> "⤢"; 10 -> "✥"; 11 -> "⊘"; 12 -> "?"; 13 -> "↑"
                    else -> null
                }
                if (forma == null) {
                    val escala = resources.displayMetrics.density
                    canvas.scale(escala, escala)
                    tinta.strokeWidth = 2f
                } else tinta.strokeWidth = dp(3).toFloat()
                for (borde in listOf(true, false)) {
                    tinta.color = if (borde) Color.BLACK else Color.WHITE
                    tinta.style = if (borde) android.graphics.Paint.Style.STROKE else android.graphics.Paint.Style.FILL
                    if (forma == null) canvas.drawPath(flecha, tinta)
                    else canvas.drawText(forma, 0f, -(tinta.ascent() + tinta.descent()) / 2, tinta)
                }
            }
        }
        raiz.addView(puntero, FrameLayout.LayoutParams(-1, -1))
        teclado = Teclado(this)
        raiz.addView(teclado, FrameLayout.LayoutParams(1, 1))
        espera = TextView(this).apply {
            text = "Esperando la imagen…"; setTextColor(Color.parseColor("#B7CDE1")); textSize = 16f
        }
        raiz.addView(espera, FrameLayout.LayoutParams(-2, -2, Gravity.CENTER))

        val panel = LinearLayout(this).apply { orientation = LinearLayout.VERTICAL }
        barra = LinearLayout(this).apply {
            orientation = LinearLayout.HORIZONTAL; gravity = Gravity.CENTER_VERTICAL
            setPadding(dp(14), dp(6), dp(6), dp(6))
            background = GradientDrawable().apply { setColor(Color.parseColor("#E6071426")); cornerRadius = dp(14).toFloat() }
        }
        titulo = TextView(this).apply { setTextColor(Color.WHITE); textSize = 14f; maxLines = 1 }
        barra.addView(titulo, LinearLayout.LayoutParams(0, -2, 1f))
        barra.agregar(boton("Teclado", "#244664") { alternarTeclado() }.apply { tag = "control" })
        barra.agregar(boton("Pegar", "#244664") { pegar() }.apply { tag = "texto" })
        barra.agregar(boton("Ocultar", "#244664") { ocultarBarra(true) })
        barra.agregar(boton("Finalizar", "#E5484D") { finalizar() })
        panel.addView(barra, LinearLayout.LayoutParams(-1, -2))
        datos = TextView(this).apply {
            setTextColor(Color.WHITE); textSize = 13f
            setBackgroundColor(Color.parseColor("#E6071426"))
            setPadding(dp(12), 0, dp(12), dp(4))
        }
        panel.addView(datos, LinearLayout.LayoutParams(-2, -2))

        val fila = LinearLayout(this).apply { orientation = LinearLayout.HORIZONTAL; setPadding(0, dp(6), 0, 0) }
        for ((texto, vk) in listOf("Esc" to 0x1B, "Tab" to 0x09, "Win" to 0x5B, "Supr" to 0x2E, "Inicio" to 0x24,
                "Fin" to 0x23, "←" to 0x25, "↑" to 0x26, "↓" to 0x28, "→" to 0x27, "F5" to 0x74)) {
            fila.agregar(boton(texto, "#CC10243C") { tecla(vk) })
        }
        especiales = HorizontalScrollView(this).apply {
            addView(fila); visibility = View.GONE; isHorizontalScrollBarEnabled = false
        }
        panel.addView(especiales, LinearLayout.LayoutParams(-1, -2))
        raiz.addView(panel, FrameLayout.LayoutParams(-1, -2, Gravity.TOP).apply { setMargins(dp(12), dp(8), dp(12), 0) })

        mostrar = boton("☰", "#E6071426") { ocultarBarra(false) }.apply { visibility = View.GONE }
        raiz.addView(mostrar, FrameLayout.LayoutParams(dp(52), dp(44), Gravity.TOP or Gravity.END).apply {
            setMargins(0, dp(8), dp(12), 0)
        })
        setContentView(raiz)
        pantallaCompleta()
        actualizarBarra()

        lienzo.surfaceTextureListener = object : TextureView.SurfaceTextureListener {
            override fun onSurfaceTextureAvailable(st: SurfaceTexture, w: Int, h: Int) = iniciarDecodificador(st)
            override fun onSurfaceTextureSizeChanged(st: SurfaceTexture, w: Int, h: Int) = ajustar()
            override fun onSurfaceTextureDestroyed(st: SurfaceTexture): Boolean { detenerDecodificador(); return true }
            override fun onSurfaceTextureUpdated(st: SurfaceTexture) {
                val visto = decodificador?.presentado(st.timestamp) ?: return
                Sesiones.mostrado(visto.sesion, visto.numero)
                bytes += visto.bytes
                cuadros++
                espera.visibility = View.GONE
            }
        }
        lienzo.addOnLayoutChangeListener { _, _, _, _, _, _, _, _, _ -> ajustar() }
        gestos()
    }

    override fun onStart() {
        super.onStart()
        Sesiones.usar()
        Sesiones.alMover = { puntero.postInvalidateOnAnimation() }
        puntero.invalidate()
        desde = SystemClock.elapsedRealtime()
        bytes = 0; cuadros = 0
        principal.postDelayed(medir, 1000)
        Sesiones.escuchar(alCambiar)
        principal.removeCallbacks(cortarEnSegundoPlano)
        if (Sesiones.rol != ClienteRelay.Rol.VIENDO) finish() else actualizarBarra()
        getSystemService(ClipboardManager::class.java).addPrimaryClipChangedListener(alCopiar)
    }

    // Portapapeles automático (entrada 039): lo que se copia en el teléfono mientras el visor está a
    // la vista pasa solo al otro equipo. Android solo deja leerlo con la app en primer plano.
    private val alCopiar = ClipboardManager.OnPrimaryClipChangedListener { sincronizarPortapapeles() }

    private fun textoDelPortapapeles(): String = runCatching {
        getSystemService(ClipboardManager::class.java).primaryClip
            ?.takeIf { it.itemCount > 0 }?.getItemAt(0)?.coerceToText(this)?.toString().orEmpty()
    }.getOrDefault("")

    private fun sincronizarPortapapeles() {
        if (!Sesiones.comparteTexto) return
        Sesiones.sincronizarPortapapeles(textoDelPortapapeles())
    }

    override fun onStop() {
        runCatching { getSystemService(ClipboardManager::class.java).removePrimaryClipChangedListener(alCopiar) }
        principal.removeCallbacks(medir)
        Sesiones.alMover = null
        Sesiones.dejar(alCambiar)
        soltarTodo()
        // Fuera de la vista no tiene sentido seguir recibiendo video: un minuto de margen y se corta.
        if (!isChangingConfigurations && !isFinishing) principal.postDelayed(cortarEnSegundoPlano, 60_000)
        Sesiones.soltar()
        super.onStop()
    }

    override fun onDestroy() {
        principal.removeCallbacks(cortarEnSegundoPlano)
        if (isFinishing && Sesiones.rol == ClienteRelay.Rol.VIENDO) Sesiones.terminar()
        detenerDecodificador()
        super.onDestroy()
    }

    override fun onWindowFocusChanged(conFoco: Boolean) {
        super.onWindowFocusChanged(conFoco)
        if (conFoco) { pantallaCompleta(); sincronizarPortapapeles() }
    }

    @Deprecated("Atrás termina la sesión")
    override fun onBackPressed() = finalizar()

    private fun finalizar() {
        soltarTodo()
        Sesiones.terminar()
        finish()
    }

    private fun ocultarBarra(ocultar: Boolean) {
        barra.visibility = if (ocultar) View.GONE else View.VISIBLE
        datos.visibility = barra.visibility
        mostrar.visibility = if (ocultar) View.VISIBLE else View.GONE
        if (ocultar) especiales.visibility = View.GONE
    }

    private fun actualizarBarra() {
        if (!::titulo.isInitialized) return
        val id = Sesiones.destino.toString().chunked(3).joinToString(" ")
        titulo.text = if (Sesiones.controla) "Controlando $id" else "Viendo $id  ·  Solo ver"
        for (i in 0 until barra.childCount) {
            val v = barra.getChildAt(i)
            when (v.tag) {
                "control" -> v.visibility = if (Sesiones.controla) View.VISIBLE else View.GONE
                "texto" -> v.visibility = if (Sesiones.comparteTexto) View.VISIBLE else View.GONE
            }
        }
    }

    @Suppress("DEPRECATION")
    private fun pantallaCompleta() {
        window.decorView.systemUiVisibility = View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY or View.SYSTEM_UI_FLAG_FULLSCREEN or
            View.SYSTEM_UI_FLAG_HIDE_NAVIGATION or View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN or
            View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION or View.SYSTEM_UI_FLAG_LAYOUT_STABLE
    }

    // ---- Decodificación ------------------------------------------------------------------------

    private fun iniciarDecodificador(st: SurfaceTexture) {
        detenerDecodificador()
        val d = Decodificador(Surface(st)) { w, h ->
            principal.post {
                videoAncho = w; videoAlto = h; zoom = 1f; dx = 0f; dy = 0f
                ajustar()
            }
        }
        decodificador = d
        Sesiones.recibirVideo(d::recibir)
    }

    private fun detenerDecodificador() {
        Sesiones.recibirVideo(null)
        decodificador?.detener()
        decodificador = null
    }

    // ---- Encuadre, zoom y desplazamiento -------------------------------------------------------

    private class Encuadre(val izquierda: Float, val arriba: Float, val ancho: Float, val alto: Float)

    /** Dónde se dibuja la imagen dentro del lienzo, con el zoom y el desplazamiento aplicados. */
    private fun encuadre(): Encuadre? {
        val vw = lienzo.width.toFloat()
        val vh = lienzo.height.toFloat()
        if (vw <= 0f || vh <= 0f || videoAncho <= 0 || videoAlto <= 0) return null
        val base = minOf(vw / videoAncho, vh / videoAlto)
        val w = videoAncho * base * zoom
        val h = videoAlto * base * zoom
        val mx = maxOf(0f, (w - vw) / 2)
        val my = maxOf(0f, (h - vh) / 2)
        dx = dx.coerceIn(-mx, mx)
        dy = dy.coerceIn(-my, my)
        return Encuadre((vw - w) / 2 + dx, (vh - h) / 2 + dy, w, h)
    }

    private fun ajustar() {
        val e = encuadre() ?: return
        puntero.invalidate()
        lienzo.setTransform(Matrix().apply {
            setScale(e.ancho / lienzo.width, e.alto / lienzo.height)
            postTranslate(e.izquierda, e.arriba)
        })
    }

    private fun acercar(factor: Float, fx: Float, fy: Float) {
        val nuevo = (zoom * factor).coerceIn(1f, 6f)
        val f = nuevo / zoom
        // El punto bajo los dedos queda quieto.
        val px = fx - lienzo.width / 2f - dx
        val py = fy - lienzo.height / 2f - dy
        dx = fx - lienzo.width / 2f - px * f
        dy = fy - lienzo.height / 2f - py * f
        zoom = nuevo
        ajustar()
    }

    /** Punto de la pantalla del teléfono → 0..65535 sobre la imagen del otro equipo. */
    private fun remoto(px: Float, py: Float): Pair<Int, Int>? {
        val e = encuadre() ?: return null
        val x = ((px - e.izquierda) / e.ancho).coerceIn(0f, 1f)
        val y = ((py - e.arriba) / e.alto).coerceIn(0f, 1f)
        return (x * 65535).toInt() to (y * 65535).toInt()
    }

    // ---- Gestos -------------------------------------------------------------------------------

    private fun gestos() {
        val escala = ScaleGestureDetector(this, object : ScaleGestureDetector.SimpleOnScaleGestureListener() {
            override fun onScale(g: ScaleGestureDetector): Boolean { acercar(g.scaleFactor, g.focusX, g.focusY); return true }
        })
        val toques = GestureDetector(this, object : GestureDetector.SimpleOnGestureListener() {
            override fun onScroll(e1: MotionEvent?, e2: MotionEvent, distX: Float, distY: Float): Boolean {
                dx -= distX; dy -= distY; ajustar(); return true
            }
            override fun onSingleTapConfirmed(e: MotionEvent): Boolean {
                ocultarBarra(barra.visibility == View.VISIBLE)
                return true
            }
            override fun onDoubleTap(e: MotionEvent): Boolean {
                zoom = if (zoom > 1.01f) 1f else 2.5f
                if (zoom == 1f) { dx = 0f; dy = 0f }
                ajustar()
                return true
            }
        })
        lienzo.setOnTouchListener { _, e ->
            if (Sesiones.controla) tocarConControl(e)
            else {
                escala.onTouchEvent(e)
                if (!escala.isInProgress) toques.onTouchEvent(e)
            }
            true
        }
    }

    private val margen by lazy { ViewConfiguration.get(this).scaledTouchSlop.toFloat() }
    private var dedos = 0            // 0 ninguno, 1 un dedo, 2 dos dedos
    private var inicioX = 0f
    private var inicioY = 0f
    private var arrastrando = false
    private var largo = false
    private var ultimoMovimiento = 0L
    private var separacion = 0f
    private var medioX = 0f
    private var medioY = 0f
    private var rueda = 0f
    private val presionLarga = Runnable {
        if (dedos == 1 && !arrastrando) { largo = true; clic(inicioX, inicioY, Protocolo.BOTON_DERECHO) }
    }

    private fun mover(x: Float, y: Float) {
        val (rx, ry) = remoto(x, y) ?: return
        Sesiones.input(Protocolo.EV_MOVER, rx, ry)
    }

    private fun botonRemoto(tipo: Int, x: Float, y: Float, boton: Int) {
        val (rx, ry) = remoto(x, y) ?: return
        Sesiones.input(tipo, rx, ry, boton)
    }

    private fun clic(x: Float, y: Float, boton: Int) {
        mover(x, y)
        botonRemoto(Protocolo.EV_BAJAR, x, y, boton)
        botonRemoto(Protocolo.EV_SUBIR, x, y, boton)
    }

    private fun distancia(e: MotionEvent) =
        Math.hypot((e.getX(0) - e.getX(1)).toDouble(), (e.getY(0) - e.getY(1)).toDouble()).toFloat()

    private fun tocarConControl(e: MotionEvent) {
        when (e.actionMasked) {
            MotionEvent.ACTION_DOWN -> {
                dedos = 1; inicioX = e.x; inicioY = e.y; arrastrando = false; largo = false
                principal.postDelayed(presionLarga, 550)
            }
            MotionEvent.ACTION_POINTER_DOWN -> {
                principal.removeCallbacks(presionLarga)
                if (arrastrando) { botonRemoto(Protocolo.EV_SUBIR, inicioX, inicioY, Protocolo.BOTON_IZQUIERDO); arrastrando = false }
                if (e.pointerCount >= 2) {
                    dedos = 2; rueda = 0f; separacion = distancia(e)
                    medioX = (e.getX(0) + e.getX(1)) / 2; medioY = (e.getY(0) + e.getY(1)) / 2
                }
            }
            MotionEvent.ACTION_MOVE -> when {
                dedos == 1 -> {
                    if (!arrastrando && !largo &&
                        Math.hypot((e.x - inicioX).toDouble(), (e.y - inicioY).toDouble()) > margen) {
                        principal.removeCallbacks(presionLarga)
                        arrastrando = true
                        mover(inicioX, inicioY)
                        botonRemoto(Protocolo.EV_BAJAR, inicioX, inicioY, Protocolo.BOTON_IZQUIERDO)
                    }
                    val ahora = SystemClock.uptimeMillis()
                    if (arrastrando && ahora - ultimoMovimiento >= 16) { ultimoMovimiento = ahora; mover(e.x, e.y) }
                }
                dedos == 2 && e.pointerCount >= 2 -> {
                    val s = distancia(e)
                    val mx = (e.getX(0) + e.getX(1)) / 2
                    val my = (e.getY(0) + e.getY(1)) / 2
                    if (separacion > 0f && s > 0f) acercar(s / separacion, mx, my)
                    if (zoom > 1.01f) { dx += mx - medioX; dy += my - medioY; ajustar() }
                    else {
                        // Dos dedos sin zoom: rueda del mouse (arrastrar hacia abajo sube, como en el teléfono).
                        rueda += my - medioY
                        val paso = dp(40).toFloat()
                        while (Math.abs(rueda) >= paso) {
                            val arriba = rueda > 0
                            remoto(mx, my)?.let { (rx, ry) ->
                                Sesiones.input(Protocolo.EV_RUEDA, rx, ry, rueda = if (arriba) 120 else -120)
                            }
                            rueda += if (arriba) -paso else paso
                        }
                    }
                    separacion = s; medioX = mx; medioY = my
                }
            }
            MotionEvent.ACTION_UP -> {
                principal.removeCallbacks(presionLarga)
                if (dedos == 1) {
                    if (arrastrando) { mover(e.x, e.y); botonRemoto(Protocolo.EV_SUBIR, e.x, e.y, Protocolo.BOTON_IZQUIERDO) }
                    else if (!largo) clic(inicioX, inicioY, Protocolo.BOTON_IZQUIERDO)
                }
                dedos = 0; arrastrando = false
            }
            MotionEvent.ACTION_CANCEL -> soltarTodo()
        }
    }

    private fun soltarTodo() {
        principal.removeCallbacks(presionLarga)
        if (arrastrando) botonRemoto(Protocolo.EV_SUBIR, inicioX, inicioY, Protocolo.BOTON_IZQUIERDO)
        arrastrando = false; dedos = 0
    }

    // ---- Teclado y portapapeles ---------------------------------------------------------------

    private fun tecla(vk: Int) {
        Sesiones.input(Protocolo.EV_TECLA_ABAJO, tecla = vk)
        Sesiones.input(Protocolo.EV_TECLA_ARRIBA, tecla = vk)
    }

    /** Texto ya compuesto, en pedazos de hasta 64 bytes sin partir caracteres. */
    private fun texto(t: String) {
        var resto = t
        while (resto.isNotEmpty()) {
            val parte = Protocolo.recortarUtf8(resto, Protocolo.MAX_TEXTO_INPUT).ifEmpty { resto.take(1) }
            Sesiones.input(Protocolo.EV_TEXTO, texto = parte)
            resto = resto.substring(parte.length)
        }
    }

    private fun alternarTeclado() {
        val imm = getSystemService(InputMethodManager::class.java)
        if (especiales.visibility == View.VISIBLE) {
            especiales.visibility = View.GONE
            imm.hideSoftInputFromWindow(teclado.windowToken, 0)
        } else {
            especiales.visibility = View.VISIBLE
            teclado.requestFocus()
            @Suppress("DEPRECATION")
            imm.showSoftInput(teclado, InputMethodManager.SHOW_FORCED)
        }
    }

    private fun pegar() {
        val t = textoDelPortapapeles()
        if (t.isEmpty()) { Toast.makeText(this, "El portapapeles del teléfono está vacío.", Toast.LENGTH_SHORT).show(); return }
        if (!Sesiones.enviarPortapapeles(t)) return
        if (Sesiones.controla) {  // Ctrl+V en el otro equipo
            Sesiones.input(Protocolo.EV_TECLA_ABAJO, tecla = 0x11)
            tecla(0x56)
            Sesiones.input(Protocolo.EV_TECLA_ARRIBA, tecla = 0x11)
        }
        Toast.makeText(this, "Portapapeles enviado al otro equipo.", Toast.LENGTH_SHORT).show()
    }

    private fun esTexto(e: KeyEvent): Boolean {
        val c = e.unicodeChar
        return c != 0 && !e.isCtrlPressed && !e.isAltPressed && !Character.isISOControl(c)
    }

    // Teclado físico (o el del teléfono cuando manda teclas en vez de texto).
    override fun onKeyDown(keyCode: Int, event: KeyEvent): Boolean {
        if (!Sesiones.controla || keyCode == KeyEvent.KEYCODE_BACK) return super.onKeyDown(keyCode, event)
        if (esTexto(event)) { texto(String(Character.toChars(event.unicodeChar))); return true }
        val vk = Teclas.vk(keyCode) ?: return super.onKeyDown(keyCode, event)
        Sesiones.input(Protocolo.EV_TECLA_ABAJO, tecla = vk)
        return true
    }

    override fun onKeyUp(keyCode: Int, event: KeyEvent): Boolean {
        if (!Sesiones.controla || keyCode == KeyEvent.KEYCODE_BACK) return super.onKeyUp(keyCode, event)
        if (esTexto(event)) return true
        val vk = Teclas.vk(keyCode) ?: return super.onKeyUp(keyCode, event)
        Sesiones.input(Protocolo.EV_TECLA_ARRIBA, tecla = vk)
        return true
    }

    /** Vista invisible que recibe el teclado del teléfono y lo convierte en INPUT. */
    private inner class Teclado(contexto: Context) : View(contexto) {
        init { isFocusable = true; isFocusableInTouchMode = true }

        override fun onCheckIsTextEditor() = true

        override fun onCreateInputConnection(info: EditorInfo): InputConnection {
            // Sin sugerencias ni texto en composición: cada tecla sale enseguida.
            info.inputType = InputType.TYPE_CLASS_TEXT or InputType.TYPE_TEXT_VARIATION_VISIBLE_PASSWORD or
                InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS
            info.imeOptions = EditorInfo.IME_FLAG_NO_EXTRACT_UI or EditorInfo.IME_FLAG_NO_FULLSCREEN or EditorInfo.IME_ACTION_NONE
            return object : BaseInputConnection(this, false) {
                override fun commitText(t: CharSequence, posicion: Int): Boolean {
                    val s = t.toString()
                    if (s == "\n") tecla(0x0D) else if (s.isNotEmpty()) texto(s)
                    return true
                }

                override fun deleteSurroundingText(antes: Int, despues: Int): Boolean {
                    repeat(antes.coerceAtMost(64)) { tecla(0x08) }
                    repeat(despues.coerceAtMost(64)) { tecla(0x2E) }
                    return true
                }

                override fun sendKeyEvent(e: KeyEvent): Boolean {
                    val vk = Teclas.vk(e.keyCode)
                    if (vk == null) {
                        if (e.action == KeyEvent.ACTION_DOWN && esTexto(e)) texto(String(Character.toChars(e.unicodeChar)))
                        return true
                    }
                    Sesiones.input(if (e.action == KeyEvent.ACTION_DOWN) Protocolo.EV_TECLA_ABAJO else Protocolo.EV_TECLA_ARRIBA,
                        tecla = vk)
                    return true
                }

                override fun performEditorAction(accion: Int): Boolean { tecla(0x0D); return true }
            }
        }
    }
}

/** Teclas de Android → códigos de tecla virtual de Windows (las que no son texto). */
object Teclas {
    fun vk(k: Int): Int? = when (k) {
        KeyEvent.KEYCODE_ENTER, KeyEvent.KEYCODE_NUMPAD_ENTER -> 0x0D
        KeyEvent.KEYCODE_DEL -> 0x08
        KeyEvent.KEYCODE_FORWARD_DEL -> 0x2E
        KeyEvent.KEYCODE_TAB -> 0x09
        KeyEvent.KEYCODE_ESCAPE -> 0x1B
        KeyEvent.KEYCODE_SPACE -> 0x20
        KeyEvent.KEYCODE_DPAD_LEFT -> 0x25
        KeyEvent.KEYCODE_DPAD_UP -> 0x26
        KeyEvent.KEYCODE_DPAD_RIGHT -> 0x27
        KeyEvent.KEYCODE_DPAD_DOWN -> 0x28
        KeyEvent.KEYCODE_MOVE_HOME -> 0x24
        KeyEvent.KEYCODE_MOVE_END -> 0x23
        KeyEvent.KEYCODE_PAGE_UP -> 0x21
        KeyEvent.KEYCODE_PAGE_DOWN -> 0x22
        KeyEvent.KEYCODE_INSERT -> 0x2D
        KeyEvent.KEYCODE_SHIFT_LEFT -> 0xA0
        KeyEvent.KEYCODE_SHIFT_RIGHT -> 0xA1
        KeyEvent.KEYCODE_CTRL_LEFT -> 0xA2
        KeyEvent.KEYCODE_CTRL_RIGHT -> 0xA3
        KeyEvent.KEYCODE_ALT_LEFT -> 0xA4
        KeyEvent.KEYCODE_ALT_RIGHT -> 0xA5
        KeyEvent.KEYCODE_META_LEFT -> 0x5B
        KeyEvent.KEYCODE_META_RIGHT -> 0x5C
        in KeyEvent.KEYCODE_A..KeyEvent.KEYCODE_Z -> 0x41 + (k - KeyEvent.KEYCODE_A)
        in KeyEvent.KEYCODE_0..KeyEvent.KEYCODE_9 -> 0x30 + (k - KeyEvent.KEYCODE_0)
        in KeyEvent.KEYCODE_F1..KeyEvent.KEYCODE_F12 -> 0x70 + (k - KeyEvent.KEYCODE_F1)
        else -> null
    }
}

/**
 * Decodifica VP8 con MediaCodec en un hilo propio y dibuja sobre [superficie]. Si se acumulan
 * fotogramas (red o equipo lentos) descarta hasta el próximo fotograma clave, igual que el relay.
 */
class Decodificador(private val superficie: Surface, private val alTamano: (Int, Int) -> Unit) {
    // La textura puede saltar salidas. Correlacionar su timestamp exacto, nunca el último VIDEO recibido.
    class Cuadro(val sesion: ByteArray, val numero: Long, val bytes: Int)
    private val enviados = LinkedHashMap<Long, Cuadro>()
    private val liberados = LinkedHashMap<Long, Cuadro>()
    private var pts = 0L

    @Synchronized fun presentado(ns: Long): Cuadro? {
        val cuadro = liberados[ns] ?: return null
        while (liberados.isNotEmpty() && liberados.keys.first() <= ns) liberados.remove(liberados.keys.first())
        return cuadro
    }

    private fun drenar(c: MediaCodec, info: MediaCodec.BufferInfo, espera: Long) {
        var plazo = espera
        while (true) {
            val i = c.dequeueOutputBuffer(info, plazo)
            if (i == MediaCodec.INFO_TRY_AGAIN_LATER) return
            plazo = 0
            if (i < 0) continue
            val cuadro = enviados.remove(info.presentationTimeUs)
            if (cuadro == null) { c.releaseOutputBuffer(i, false); continue }
            val ns = System.nanoTime()
            synchronized(this) {
                if (liberados.size >= 32) liberados.remove(liberados.keys.first())
                liberados[ns] = cuadro
            }
            c.releaseOutputBuffer(i, ns)
        }
    }

    private val cola = LinkedBlockingDeque<Protocolo.Video>()
    @Volatile private var activo = true
    @Volatile private var descarto = false
    private val hilo = Thread({ bucle() }, "kairos-vp8").apply { isDaemon = true; start() }

    fun recibir(v: Protocolo.Video) {
        if (!activo) return
        if (cola.size >= MAX_EN_COLA) {
            cola.clear()
            descarto = true  // sin los anteriores, los fotogramas que siguen no se pueden decodificar
        }
        cola.offer(v)
    }

    fun detener() {
        activo = false
        hilo.interrupt()
        runCatching { hilo.join(1500) }
        superficie.release()
    }

    private fun bucle() {
        var codec: MediaCodec? = null
        var ancho = 0
        var alto = 0
        var necesitaClave = true
        val info = MediaCodec.BufferInfo()
        try {
            while (activo) {
                val v = cola.poll(if (enviados.isEmpty()) 200 else 8, TimeUnit.MILLISECONDS)
                try {
                    if (v == null) {
                        if (enviados.isNotEmpty()) codec?.let { drenar(it, info, 0) }
                        continue
                    }
                    if (descarto) { descarto = false; necesitaClave = true }
                    if (v.ancho != ancho || v.alto != alto) necesitaClave = true
                    if (necesitaClave && !v.clave) continue
                    if (codec == null || v.ancho != ancho || v.alto != alto) {
                        codec?.run { runCatching { stop() }; release() }
                        codec = null
                        enviados.clear()
                        val c = MediaCodec.createDecoderByType(MIME)
                        codec = c
                        val f = MediaFormat.createVideoFormat(MIME, v.ancho, v.alto).apply {
                            // Menor demora posible: sin reordenar ni esperar (Android 11+ lo respeta).
                            if (android.os.Build.VERSION.SDK_INT >= 30) setInteger(MediaFormat.KEY_LOW_LATENCY, 1)
                            if (android.os.Build.VERSION.SDK_INT >= 23) setInteger(MediaFormat.KEY_PRIORITY, 0)
                        }
                        c.configure(f, superficie, null, 0)
                        c.start()
                        ancho = v.ancho
                        alto = v.alto
                        alTamano(ancho, alto)
                    }
                    val c = codec!!
                    val entrada = c.dequeueInputBuffer(100_000)
                    if (entrada >= 0) {
                        val b = c.getInputBuffer(entrada)!!
                        b.clear()
                        b.put(v.datos)
                        pts += 16_667L
                        if (enviados.size >= 32) enviados.remove(enviados.keys.first())
                        enviados[pts] = Cuadro(v.sesion, v.secuencia, v.datos.size)
                        c.queueInputBuffer(entrada, 0, v.datos.size, pts, 0)
                        necesitaClave = false
                    } else necesitaClave = true  // se perdió este fotograma: los siguientes no se pueden decodificar
                    // Se dibuja apenas sale: sin esperar la hora del fotograma, para la menor demora posible.
                    drenar(c, info, 5_000)
                } catch (e: Exception) {
                    // Decodificador en mal estado o tamaño no soportado: se rearma con el próximo clave.
                    codec?.run { runCatching { stop() }; runCatching { release() } }
                    codec = null
                    enviados.clear()
                    ancho = 0
                    alto = 0
                    necesitaClave = true
                }
            }
        } catch (e: InterruptedException) {
        } finally {
            codec?.run { runCatching { stop() }; runCatching { release() } }
        }
    }

    companion object {
        private const val MIME = "video/x-vnd.on2.vp8"
        private const val MAX_EN_COLA = 8
    }
}
