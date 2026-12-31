package ar.com.grupokairos.remote

/** Publicaciones de Android en hora de Argentina, de la más reciente a la más antigua. */
object Historial {
    class Entrada(val version: String, val fechaHora: String, val resumen: String)

    const val VISIBLES = 4
    val entradas = listOf(
        Entrada("0.5.1", "31/12/2026 15:30", "Informa al panel si inicia con el teléfono. " +
            "La contraseña de acceso se guarda en el panel. Se actualiza sola sin sesión (Android 12 o posterior). " +
            "Historial de versiones."),
        Entrada("0.5.0", "29/12/2026 21:46", "Disponible con la app cerrada, fluidez como Windows, Mis equipos y buscar actualizaciones."),
        Entrada("0.4.3", "29/12/2026 11:17", "Imagen nítida, escribir y pegar el ID y Mis equipos."),
        Entrada("0.4.2", "29/12/2026 08:55", "Mis equipos y batería."),
        Entrada("0.4.1", "29/12/2026 01:33", "App y complemento de control en dos APK firmados."),
        Entrada("0.4.0", "29/12/2026 00:52", "Portapapeles, fluidez y nuevo diseño."),
        Entrada("0.3.0", "29/12/2026 00:06", "Ver y controlar un teléfono desde la PC. Ajustes."),
        Entrada("0.2.0", "28/12/2026 20:13", "Control con mouse y teclado, portapapeles y acceso con contraseña.")
    )
}
