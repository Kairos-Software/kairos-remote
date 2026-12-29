// Ajustes guardados en el teléfono (entrada 038). Los usa la pantalla Ajustes y el servicio que
// comparte la pantalla. La contraseña de acceso sin confirmación se guarda cifrada con una clave
// AES del almacén de claves de Android, que nunca sale del teléfono.
package ar.com.grupokairos.remote

import android.content.Context
import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.util.Base64
import java.security.KeyStore
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec

class Preferencias(contexto: Context) {
    private val p = contexto.applicationContext.getSharedPreferences("local", 0)

    /** Calidad de la pantalla que comparte el teléfono: lado mayor en píxeles y kbit/s. */
    class Calidad(val nombre: String, val ladoMayor: Int, val kbps: Int)

    /** Recibir asistencia: si está apagado, las solicitudes se rechazan solas («no acepta solicitudes»). */
    var aceptarSolicitudes: Boolean
        get() = p.getBoolean("aceptar", true)
        set(v) = p.edit().putBoolean("aceptar", v).apply()

    /** Conceder control (toques y teclado) cuando la persona acepta o entra con contraseña. */
    var permitirControl: Boolean
        get() = p.getBoolean("control", true)
        set(v) = p.edit().putBoolean("control", v).apply()

    var permitirPortapapeles: Boolean
        get() = p.getBoolean("portapapeles", true)
        set(v) = p.edit().putBoolean("portapapeles", v).apply()

    /** Seguir conectado al servicio de sesiones con la app cerrada (notificación fija). */
    var segundoPlano: Boolean
        get() = p.getBoolean("segundo_plano", false)
        set(v) = p.edit().putBoolean("segundo_plano", v).apply()

    /** Conectarse solo al encender el teléfono (requiere segundoPlano). */
    var iniciarConTelefono: Boolean
        get() = p.getBoolean("arranque", false)
        set(v) = p.edit().putBoolean("arranque", v).apply()

    /** Índice en [CALIDADES]. */
    var calidad: Int
        get() = p.getInt("calidad", 1).coerceIn(0, CALIDADES.size - 1)
        set(v) = p.edit().putInt("calidad", v.coerceIn(0, CALIDADES.size - 1)).apply()

    /** Uno de [FPS]. */
    var fps: Int
        get() = p.getInt("fps", 20).let { if (it in FPS) it else 20 }
        set(v) = p.edit().putInt("fps", if (v in FPS) v else 20).apply()

    var ocultarId: Boolean
        get() = p.getBoolean("hide", false)
        set(v) = p.edit().putBoolean("hide", v).apply()

    /** Cuenta del panel a la que está vinculado el dispositivo (entrada 039); vacío si ninguna. */
    var cuenta: String
        get() = p.getString("cuenta", "") ?: ""
        set(v) = p.edit().putString("cuenta", v).apply()
    var cuentaNombre: String
        get() = p.getString("cuenta_nombre", "") ?: ""
        set(v) = p.edit().putString("cuenta_nombre", v).apply()

    /** ID de este dispositivo según el último alta (vacío si todavía no se registró). */
    val id: String get() = p.getString("id", "") ?: ""

    // ---- Acceso sin confirmación -----------------------------------------------------------

    val accesoConfigurado: Boolean get() = p.contains("acceso")

    /** false si la contraseña no cumple (8 caracteres como mínimo, 128 bytes de UTF-8 como máximo). */
    fun guardarClave(clave: String): Boolean {
        if (!Acceso.claveValida(clave)) return false
        return runCatching {
            val c = Cipher.getInstance("AES/GCM/NoPadding")
            c.init(Cipher.ENCRYPT_MODE, claveAlmacen())
            val datos = clave.toByteArray(Charsets.UTF_8)
            val cifrado = c.iv + c.doFinal(datos)
            datos.fill(0)
            p.edit().putString("acceso", Base64.encodeToString(cifrado, Base64.NO_WRAP)).commit()
        }.getOrDefault(false)
    }

    fun borrarClave() { p.edit().remove("acceso").commit() }

    /** La contraseña descifrada, o null si no hay o no se puede leer. Solo para calcular la prueba. */
    fun clave(): String? = runCatching {
        val crudo = Base64.decode(p.getString("acceso", null) ?: return null, Base64.NO_WRAP)
        if (crudo.size <= 12) return null
        val c = Cipher.getInstance("AES/GCM/NoPadding")
        c.init(Cipher.DECRYPT_MODE, claveAlmacen(), GCMParameterSpec(128, crudo, 0, 12))
        String(c.doFinal(crudo, 12, crudo.size - 12), Charsets.UTF_8)
    }.getOrNull()

    private fun claveAlmacen(): SecretKey {
        val ks = KeyStore.getInstance("AndroidKeyStore").apply { load(null) }
        (ks.getKey("acceso", null) as? SecretKey)?.let { return it }
        return KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, "AndroidKeyStore").run {
            init(KeyGenParameterSpec.Builder("acceso", KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT)
                .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
                .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
                .build())
            generateKey()
        }
    }

    companion object {
        val CALIDADES = listOf(
            Calidad("Ahorro", 960, 1500),
            Calidad("Equilibrada", 1280, 3000),
            Calidad("Alta", 1920, 6000),
        )
        val FPS = listOf(10, 15, 20, 30, 60)  // 60 desde la entrada 044
    }
}
