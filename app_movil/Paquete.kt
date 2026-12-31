package ar.com.grupokairos.remote

import java.io.InputStream
import java.io.OutputStream
import java.security.MessageDigest

/** Una solicitud iniciada y terminada durante la descarga también obliga a esperar. */
object Instalacion {
    const val REINTENTO_MS = 10 * 60_000L

    fun permitida(rol: ClienteRelay.Rol, inicio: Long, actual: Long) =
        rol == ClienteRelay.Rol.NINGUNO && inicio == actual
}

/** Metadatos de la aplicación principal. No instalar una versión igual o anterior. */
class Paquete(val version: String, val hash: String, val tamano: Long) {
    init {
        componentes(version)
        require(hash.matches(Regex("[0-9a-f]{64}")))
        require(tamano in 1..64L * 1024 * 1024)
    }

    fun verificar(entrada: InputStream, salida: OutputStream? = null) {
        val sha = MessageDigest.getInstance("SHA-256")
        var total = 0L
        val bloque = ByteArray(32768)
        while (true) {
            val n = entrada.read(bloque)
            if (n < 0) break
            total += n
            require(total <= tamano)
            sha.update(bloque, 0, n)
            salida?.write(bloque, 0, n)
        }
        require(total == tamano && sha.digest().joinToString("") { "%02x".format(it) } == hash)
    }

    companion object {
        private fun componentes(v: String): List<Int> {
            require(v.length <= 32 && v.matches(Regex("[0-9]+[.][0-9]+[.][0-9]+")))
            return v.split('.').map { it.toInt() }
        }

        fun masNueva(candidata: String, instalada: String): Boolean {
            val a = componentes(candidata)
            val b = componentes(instalada)
            for (i in a.indices) if (a[i] != b[i]) return a[i] > b[i]
            return false
        }
    }
}
