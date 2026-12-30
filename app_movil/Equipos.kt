package ar.com.grupokairos.remote

/** Contrato de /equipos v2, sobre los valores JSON ya decodificados por la plataforma. */
data class Equipo(val codigo: Long, val nombre: String, val alias: String, val enLinea: Boolean,
                  val bateria: Int?, val cargando: Boolean?, val tieneClave: Boolean) {
    val id get() = codigo.toString().chunked(3).joinToString(" ")
    fun coincide(texto: String) = nombre.contains(texto, true) || alias.contains(texto, true) ||
        codigo.toString().contains(texto.replace(" ", ""))

    companion object {
        fun leer(version: Any, filas: List<Map<String, Any?>>): List<Equipo> {
            require(version == 2 && filas.size <= 500)
            val ids = mutableSetOf<Long>()
            return filas.mapNotNull { fila ->
                // No mostrar equipos ajenos, incluso si responde un panel de la entrada 044.
                val vinculado = fila["vinculado"] as? Boolean ?: error("Falta el vínculo")
                if (!vinculado) return@mapNotNull null
                val codigo = when (val valor = fila["codigo"]) {
                    is Long -> valor
                    is Int -> valor.toLong()
                    else -> error("ID inválido")
                }
                require(Protocolo.codigoValido(codigo) && ids.add(codigo))
                val bateria = fila["bateria"]
                require(bateria == null || bateria is Int && bateria in 0..100)
                val carga = fila["cargando"]
                require(carga == null || carga is Boolean)
                Equipo(codigo, fila["nombre"] as String, fila["alias"] as String, fila["en_linea"] as Boolean,
                    bateria as Int?, carga as Boolean?, fila["tiene_clave"] as Boolean)
            }
        }
    }
}
