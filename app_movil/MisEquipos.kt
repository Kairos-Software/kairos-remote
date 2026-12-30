package ar.com.grupokairos.remote

import android.app.Activity
import android.app.AlertDialog
import android.content.Intent
import android.graphics.Color
import android.os.Bundle
import android.os.Handler
import android.os.Looper
import android.text.Editable
import android.text.TextWatcher
import android.view.View
import android.view.ViewGroup
import android.widget.*
import org.json.JSONObject

class MisEquipos : Activity() {
    private val prefs by lazy { Preferencias(this) }
    private val timer = Handler(Looper.getMainLooper())
    private val refrescar = Runnable { cargar() }
    private val cuenta by lazy { prefs.cuenta }
    private var activos = emptyList<Equipo>()
    private var visibles = emptyList<Equipo>()
    private lateinit var buscar: EditText
    private lateinit var propio: Button
    private lateinit var estado: TextView
    private var ocupado = false
    private var turno = 0
    private val fondo = Color.rgb(7, 20, 38)
    private val acento = Color.rgb(81, 228, 250)
    private fun dp(n: Int) = (n * resources.displayMetrics.density).toInt()
    private fun texto(t: String, tam: Float) = TextView(this).apply {
        text = t; textSize = tam; setTextColor(Color.WHITE)
        setPadding(dp(12), dp(6), dp(12), dp(6))
    }
    private fun boton(t: String, accion: () -> Unit) = Button(this).apply {
        text = t; isAllCaps = false; setTextColor(acento)
        setBackgroundColor(Color.rgb(16, 36, 60))
        setOnClickListener { accion() }
    }

    private val adaptador = object : BaseAdapter() {
        override fun getCount() = visibles.size
        override fun getItem(i: Int) = visibles[i]
        override fun getItemId(i: Int) = getItem(i).codigo
        override fun getView(i: Int, anterior: View?, padre: ViewGroup): View {
            val e = getItem(i)
            val fila = anterior as? LinearLayout ?: LinearLayout(this@MisEquipos).apply {
                orientation = LinearLayout.VERTICAL
                setPadding(0, dp(6), 0, dp(6))
                addView(texto("", 17f))
                addView(texto("", 14f))
            }
            val mio = e.codigo.toString() == prefs.id
            val nombre = e.alias.ifBlank { e.nombre }.ifBlank { "Sin nombre" }
            (fila.getChildAt(0) as TextView).text = nombre + if (mio) " · Este equipo" else ""
            (fila.getChildAt(1) as TextView).apply {
                val id = if (mio && prefs.ocultarId) "••• ••• •••" else e.id
                val estado = if (e.enLinea) "En línea" else "Sin conexión"
                val bateria = e.bateria?.let { " · $it %" }.orEmpty()
                text = "$id · $estado$bateria" + if (e.cargando == true) " · Cargando" else ""
                setTextColor(if (e.enLinea) acento else Color.LTGRAY)
            }
            return fila
        }
    }

    override fun onCreate(saved: Bundle?) {
        super.onCreate(saved)
        val lista = ListView(this).apply {
            setBackgroundColor(fondo)
            isFocusableInTouchMode = true
            descendantFocusability = ViewGroup.FOCUS_AFTER_DESCENDANTS
            setItemsCanFocus(true)
            fitsSystemWindows = true
            setPadding(dp(12), dp(12), dp(12), dp(16))
        }
        val cabecera = LinearLayout(this).apply {
            orientation = LinearLayout.VERTICAL
            addView(boton("‹ Volver") { finish() })
            addView(texto("Mis equipos", 26f))
            addView(texto("Tocá un equipo para conectarte. Iniciar sesión no agrega este teléfono a la lista.", 14f))
            propio = boton("Agregar este equipo a mi cuenta") {
                val id = prefs.id.toLongOrNull() ?: return@boton
                confirmar(id, activos.none { it.codigo == id })
            }
            propio.isEnabled = false
            addView(propio)
            val fila = LinearLayout(this@MisEquipos)
            buscar = EditText(this@MisEquipos).apply {
                hint = "Buscar por nombre o ID"; setSingleLine()
                setTextColor(Color.WHITE); setHintTextColor(Color.LTGRAY)
                addTextChangedListener(object : TextWatcher {
                    override fun beforeTextChanged(s: CharSequence?, a: Int, b: Int, c: Int) {}
                    override fun onTextChanged(s: CharSequence?, a: Int, b: Int, c: Int) {}
                    override fun afterTextChanged(s: Editable?) { filtrar() }
                })
            }
            fila.addView(buscar, LinearLayout.LayoutParams(0, -2, 1f))
            val agregar = boton("Agregar") {
                val id = buscar.text.toString().replace(" ", "")
                if (id.matches(Regex("[1-9][0-9]{8}"))) confirmar(id.toLong(), true)
                else aviso("Escribí el ID de nueve cifras en el buscador.")
            }
            fila.addView(agregar)
            addView(fila)
            estado = texto("Consultando al panel…", 14f)
            addView(estado)
        }
        lista.addHeaderView(cabecera, null, false)
        lista.adapter = adaptador
        lista.setOnItemClickListener { _, _, posicion, _ ->
            val e = visibles.getOrNull(posicion - lista.headerViewsCount) ?: return@setOnItemClickListener
            when {
                ocupado -> return@setOnItemClickListener
                e.codigo.toString() == prefs.id -> aviso("Este es tu equipo.")
                !Sesiones.disponible -> aviso("Ver otros equipos requiere Android 10 o posterior.")
                !Sesiones.conectado -> aviso("Esperá a que se conecte el servicio de sesiones.")
                Sesiones.rol != ClienteRelay.Rol.NINGUNO -> aviso("Ya hay una sesión o solicitud en curso.")
                else -> conectar(e)
            }
        }
        setContentView(lista)
    }

    override fun onResume() {
        super.onResume()
        Sesiones.usar()
        if (cuenta.isEmpty() || prefs.cuenta != cuenta) { finish(); return }
        cargar()
    }

    override fun onPause() {
        turno++
        ocupado = false
        timer.removeCallbacks(refrescar)
        Sesiones.soltar()
        super.onPause()
    }

    private fun aviso(t: String) = Toast.makeText(this, t, Toast.LENGTH_LONG).show()

    private fun filtrar() {
        val filtro = buscar.text.toString().trim()
        visibles = activos.filter {
            if (prefs.ocultarId && it.codigo.toString() == prefs.id)
                it.nombre.contains(filtro, true) || it.alias.contains(filtro, true)
            else it.coincide(filtro)
        }
        adaptador.notifyDataSetChanged()
        estado.text = when {
            activos.isEmpty() -> "Todavía no agregaste equipos. Agregá este teléfono o escribí otro ID y tocá Agregar."
            visibles.isEmpty() -> "No hay coincidencias. Para agregar otro equipo, escribí su ID completo."
            else -> "Equipos · ${visibles.size}"
        }
    }

    private fun confirmar(id: Long, vincular: Boolean) {
        if (ocupado) return
        val quien = if (id.toString() == prefs.id) "este equipo" else id.toString().chunked(3).joinToString(" ")
        AlertDialog.Builder(this).setMessage(if (vincular) "¿Agregar $quien a tu cuenta?" else "¿Quitar $quien de tu cuenta?")
            .setNegativeButton("Cancelar", null)
            .setPositiveButton(if (vincular) "Agregar" else "Quitar") { _, _ -> cargar(id, vincular) }.show()
    }

    private fun <T> consultar(pedido: () -> T, mostrar: (T) -> Unit) {
        if (ocupado) return
        ocupado = true
        timer.removeCallbacks(refrescar)
        val actual = ++turno
        if (cuenta != prefs.cuenta) { finish(); return }
        Thread {
            val r = runCatching(pedido)
            runOnUiThread {
                if (actual != turno || isFinishing) return@runOnUiThread
                ocupado = false
                if (cuenta != prefs.cuenta) { finish(); return@runOnUiThread }
                timer.postDelayed(refrescar, 15_000)
                r.onSuccess(mostrar).onFailure {
                    estado.text = (it as? Panel.ErrorCuenta)?.message ?: "No se pudo consultar el panel. Reintentando…"
                    aviso(estado.text.toString())
                }
            }
        }.start()
    }

    private fun cargar(id: Long? = null, vincular: Boolean = false) {
        consultar({
            if (id != null) Panel.respuestaEquipos("equipos/vincular",
                JSONObject().put("codigo", id).put("vincular", vincular))
            Panel.equipos()
        }) { lista ->
            activos = lista
            propio.isEnabled = prefs.id.isNotEmpty()
            propio.text = if (lista.any { it.codigo.toString() == prefs.id }) "Quitar este equipo de mi cuenta"
                else "Agregar este equipo a mi cuenta"
            if (id != null) buscar.text.clear()
            filtrar()
        }
    }

    private fun conectar(e: Equipo) {
        estado.text = "Conectando con ${e.id}…"
        consultar({
            if (!e.tieneClave) "" else Panel.respuestaEquipos("equipos/clave",
                JSONObject().put("codigo", e.codigo).put("accion", "ver")).get("clave") as String
        }) { clave ->
            // Nunca pasar la contraseña en el Intent ni guardarla en la interfaz.
            ocupado = true
            val actual = turno
            Sesiones.pedir(e.codigo, clave) { ok ->
                if (actual != turno) return@pedir
                ocupado = false
                if (ok) startActivity(Intent(this, Main::class.java)
                    .addFlags(Intent.FLAG_ACTIVITY_CLEAR_TOP or Intent.FLAG_ACTIVITY_SINGLE_TOP))
                else { aviso("No se pudo enviar la solicitud."); filtrar() }
            }
        }
    }
}
