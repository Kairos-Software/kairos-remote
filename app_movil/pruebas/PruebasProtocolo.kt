// Pruebas del protocolo Kairos en Kotlin (app_movil/Protocolo.kt), en la JVM de la PC.
// Los vectores esperados salen de relay/protocolo.py: así se comprueba que la app Android y el
// relay arman y leen exactamente los mismos bytes. Se ejecutan con app_movil/pruebas/probar.ps1.
package ar.com.grupokairos.remote

import kotlin.system.exitProcess

private var fallas = 0
private var pruebas = 0

private fun hex(b: ByteArray) = b.joinToString("") { "%02x".format(it) }
private fun desdeHex(s: String) = ByteArray(s.length / 2) { s.substring(it * 2, it * 2 + 2).toInt(16).toByte() }

private fun prueba(nombre: String, cuerpo: () -> Unit) {
    pruebas++
    try {
        cuerpo()
        println("ok     $nombre")
    } catch (e: Throwable) {
        fallas++
        println("FALLA  $nombre: $e")
    }
}

private fun igual(esperado: Any?, real: Any?) {
    if (esperado != real) throw AssertionError("se esperaba <$esperado> y llegó <$real>")
}

private fun rechaza(cuerpo: () -> Unit) {
    try {
        cuerpo()
    } catch (e: ErrorProtocolo) {
        return
    }
    throw AssertionError("se esperaba ErrorProtocolo")
}

private val SESION = ByteArray(16) { (it + 1).toByte() }

fun main() {
    prueba("HELLO igual al relay") {
        igual("4b5201010000002b08011220000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f1a05302e322e30",
            hex(Protocolo.trama(Protocolo.HELLO, Protocolo.hello(ByteArray(32) { it.toByte() }, "0.2.0"))))
    }
    prueba("SESSION_REQUEST igual al relay") {
        igual("4b5201020000001a0a100102030405060708090a0b0c0d0e0f1010c9ffdc85031801",
            hex(Protocolo.trama(Protocolo.SESSION_REQUEST, Protocolo.solicitud(SESION, 817315785, Protocolo.PERM_VER))))
    }
    prueba("CLOSE y SESSION_REJECT iguales al relay") {
        igual("4b520106000000140a100102030405060708090a0b0c0d0e0f101001",
            hex(Protocolo.trama(Protocolo.CLOSE, Protocolo.cierre(SESION, Protocolo.CIERRE_USUARIO))))
        igual("4b520104000000140a100102030405060708090a0b0c0d0e0f101004",
            hex(Protocolo.trama(Protocolo.SESSION_REJECT, Protocolo.rechazo(SESION, Protocolo.RECHAZO_BLOQUEADO))))
    }
    prueba("PING sin carga") { igual("4b52010800000000", hex(Protocolo.trama(Protocolo.PING))) }
    prueba("WELCOME del relay") {
        val w = Protocolo.leerWelcome(desdeHex("0885beb0b2031014"))
        igual(910958341L, w.codigo)
        igual(20, w.ping)
    }
    prueba("VIDEO del relay") {
        val v = Protocolo.leerVideo(desdeHex("0a100102030405060708090a0b0c0d0e0f1010ac0218800f20b808280132039d012a"))
        igual(hex(SESION), hex(v.sesion))
        igual(300L, v.secuencia)
        igual(1920, v.ancho)
        igual(1080, v.alto)
        igual(true, v.clave)
        igual("9d012a", hex(v.datos))
    }
    prueba("SESSION_ACCEPT del relay") {
        val a = Protocolo.leerAceptacion(desdeHex("0a100102030405060708090a0b0c0d0e0f101001"))
        igual(1, a.permisos)
    }
    prueba("SESSION_REQUEST reenviado por el relay, con UTF-8") {
        val s = Protocolo.leerSolicitud(desdeHex("0a100102030405060708090a0b0c0d0e0f1010959aef3a18012216313131203232322033333320c2b720c391414e44c39a"))
        igual(123456789L, s.destino)
        igual("111 222 333 · ÑANDÚ", s.tecnico)
    }
    prueba("Lector: tramas partidas byte a byte y varias juntas") {
        val t = Protocolo.trama(Protocolo.PING) + Protocolo.trama(Protocolo.CLOSE, Protocolo.cierre(SESION, 3)) +
            Protocolo.trama(Protocolo.PING)
        val l = Protocolo.Lector()
        for (b in t) l.agregar(byteArrayOf(b))
        igual(Protocolo.PING, l.siguiente()!!.first)
        val (tipo, carga) = l.siguiente()!!
        igual(Protocolo.CLOSE, tipo)
        igual(3, Protocolo.leerCierre(carga).motivo)
        igual(Protocolo.PING, l.siguiente()!!.first)
        igual(null, l.siguiente())
    }
    prueba("Lector: rechaza enseguida lo que no es Kairos") {
        rechaza { Protocolo.Lector().agregar("GET / HTTP/1.1".toByteArray()) }
        rechaza { Protocolo.Lector().agregar(byteArrayOf(0x4B, 0x52, 2)) }          // versión
        rechaza { Protocolo.Lector().agregar(byteArrayOf(0x4B, 0x52, 1, 13)) }      // tipo desconocido
        rechaza { Protocolo.Lector().agregar(byteArrayOf(0x4B, 0x52, 1, 0)) }
        rechaza { Protocolo.Lector().agregar(byteArrayOf(0x4B, 0x52, 1, 5, 1)) }    // más de 4 MiB
        rechaza { Protocolo.Lector().agregar(byteArrayOf(0x4B, 0x52, 1, 5, 0, 0x40, 0, 1)) }
    }
    prueba("Lector: 4 MiB exactos se aceptan") {
        val l = Protocolo.Lector()
        l.agregar(byteArrayOf(0x4B, 0x52, 1, 5, 0, 0x40, 0, 0))
        l.agregar(ByteArray(Protocolo.MAX_CARGA))
        igual(Protocolo.MAX_CARGA, l.siguiente()!!.second.size)
    }
    prueba("Mensajes inválidos") {
        rechaza { Protocolo.leerWelcome(desdeHex("0801")) }                              // ID de 1 cifra
        rechaza { Protocolo.leerWelcome(desdeHex("0885beb0b2031001")) }                  // ping de 1 s
        rechaza { Protocolo.leerWelcome(desdeHex("0885beb0b20310")) }                    // varint truncado
        rechaza { Protocolo.leerWelcome(desdeHex("0a05")) }                              // bytes truncados
        rechaza { Protocolo.leerWelcome(desdeHex("0b")) }                                // grupo
        rechaza { Protocolo.leerWelcome(desdeHex("0885beb0b20310ffffffffffffffffffff01")) }
        rechaza { Protocolo.leerAceptacion(desdeHex("0a0401020304" + "1001")) }          // sesión corta
        rechaza { Protocolo.leerAceptacion(desdeHex("0a10" + "00".repeat(16) + "1001")) } // sesión en cero
        rechaza { Protocolo.leerAceptacion(desdeHex("0a10" + hex(SESION) + "1020")) }    // permiso desconocido
        rechaza { Protocolo.leerAceptacion(desdeHex("0a10" + hex(SESION))) }             // sin permisos
        rechaza { Protocolo.leerCierre(desdeHex("0a10" + hex(SESION) + "1004")) }
        rechaza { Protocolo.leerVideo(desdeHex("0a10" + hex(SESION) + "18800f20b808")) } // sin datos
        rechaza { Protocolo.leerVideo(desdeHex("0a10" + hex(SESION) + "1881802020b8083201ff")) } // ancho > 8192
        rechaza { Protocolo.leerVideo(desdeHex("0a10" + hex(SESION) + "18800f20b80828023201ff")) } // clave = 2
        rechaza { Protocolo.leerSolicitud(desdeHex("0a10" + hex(SESION) + "10011801")) } // destino inválido
        rechaza { Protocolo.leerSolicitud(desdeHex("0a10" + hex(SESION) + "10959aef3a18012202c328")) } // UTF-8 inválido
    }
    prueba("Campos desconocidos de tipo fijo se saltean") {
        val w = Protocolo.leerWelcome(desdeHex("0885beb0b2031014" + "1d01020304" + "210102030405060708"))
        igual(910958341L, w.codigo)
    }
    prueba("Recorte UTF-8 sin partir caracteres") {
        igual("ab", Protocolo.recortarUtf8("abÑ", 3))
        igual("abÑ", Protocolo.recortarUtf8("abÑ", 4))
    }
    prueba("Prueba de acceso igual a PROTOCOLO.md (PBKDF2)") {
        igual("c2b0980d4e38dfe89f87cf6f7ea539e3e323e5ddca0c7a31b90ae2ff70621811",
            hex(Protocolo.pruebaAcceso("Clave-Prueba-2026", 960833734)))
        igual("6a2038f2a0294e35e3cd12e27857d6305247396cc3b085f59da8bfcb43f4e341",
            hex(Protocolo.pruebaAcceso("ñandú 123", 123456789)))
    }
    prueba("SESSION_REQUEST con prueba igual al relay") {
        val prueba = Protocolo.pruebaAcceso("Clave-Prueba-2026", 960833734)
        igual("0a100102030405060708090a0b0c0d0e0f1010c6d194ca0318072a20" + hex(prueba),
            hex(Protocolo.solicitud(SESION, 960833734, Protocolo.PERM_PEDIDOS, prueba)))
    }
    prueba("INPUT igual al relay") {
        igual("4b5201090000001e0a100102030405060708090a0b0c0d0e0f1010021880800220ffff032801",
            hex(Protocolo.trama(Protocolo.INPUT, Protocolo.input(SESION, Protocolo.EV_BAJAR, 32768, 65535, Protocolo.BOTON_IZQUIERDO))))
        igual("0a100102030405060708090a0b0c0d0e0f101004180a201430ef01",
            hex(Protocolo.input(SESION, Protocolo.EV_RUEDA, 10, 20, rueda = -120)))
        igual("0a100102030405060708090a0b0c0d0e0f101005380d", hex(Protocolo.input(SESION, Protocolo.EV_TECLA_ABAJO, tecla = 0x0D)))
        igual("0a100102030405060708090a0b0c0d0e0f1010074203c3b121", hex(Protocolo.input(SESION, Protocolo.EV_TEXTO, texto = "ñ!")))
    }
    prueba("CLIPBOARD igual al relay, en los dos sentidos") {
        igual("4b52010a0000001c0a100102030405060708090a0b0c0d0e0f101208686f6c610d0ac3b1",
            hex(Protocolo.trama(Protocolo.CLIPBOARD, Protocolo.portapapeles(SESION, "hola\r\nñ"))))
        val (s, t) = Protocolo.leerPortapapeles(desdeHex("0a100102030405060708090a0b0c0d0e0f101208686f6c610d0ac3b1"))
        igual(hex(SESION), hex(s))
        igual("hola\r\nñ", t)
    }
    prueba("Motivo 6 (contraseña incorrecta) se acepta; el 7 no") {
        igual(6, Protocolo.leerRechazo(desdeHex("0a10" + hex(SESION) + "1006")).motivo)
        rechaza { Protocolo.leerRechazo(desdeHex("0a10" + hex(SESION) + "1007")) }
    }
    // ---- Entrada 038: Android como equipo asistido -------------------------------------------
    prueba("SESSION_ACCEPT con plataforma Android igual al relay") {
        igual("0a100102030405060708090a0b0c0d0e0f1010071802", hex(Protocolo.aceptacion(SESION, 7)))
        val a = Protocolo.leerAceptacion(desdeHex("0a100102030405060708090a0b0c0d0e0f1010071802"))
        igual(7, a.permisos); igual(Protocolo.PLATAFORMA_ANDROID, a.plataforma)
        // Sin campo 3 (versiones anteriores) o con un valor desconocido: «sin indicar».
        igual(0, Protocolo.leerAceptacion(desdeHex("0a10" + hex(SESION) + "1001")).plataforma)
        igual(0, Protocolo.leerAceptacion(desdeHex("0a10" + hex(SESION) + "10011807")).plataforma)
    }
    prueba("SESSION_REQUEST recibido con prueba de acceso") {
        val s = Protocolo.leerSolicitud(desdeHex("0a100102030405060708090a0b0c0d0e0f1010c9ffdc850318072a20" + "05".repeat(32)))
        igual(817315785L, s.destino); igual(32, s.prueba.size)
        rechaza { Protocolo.leerSolicitud(desdeHex("0a10" + hex(SESION) + "10c9ffdc850318072a0105")) }  // prueba de 1 byte
    }
    prueba("VIDEO del teléfono igual al relay") {
        igual("0a100102030405060708090a0b0c0d0e0f10100118d00520c00c280132021002",
            hex(Protocolo.video(SESION, 1, 720, 1600, true, byteArrayOf(0x10, 0x02))))
        val v = Protocolo.leerVideo(Protocolo.video(SESION, 9, 1600, 720, false, byteArrayOf(1)))
        igual("1600x720 false 9", "${v.ancho}x${v.alto} ${v.clave} ${v.secuencia}")
    }
    prueba("INPUT recibido: valores y rangos como el relay") {
        val e = Protocolo.leerInput(desdeHex("0a100102030405060708090a0b0c0d0e0f10100218808002208080012801"))
        igual("2 32768 16384 1", "${e.tipo} ${e.x} ${e.y} ${e.boton}")
        igual(-120, Protocolo.leerInput(Protocolo.input(SESION, Protocolo.EV_RUEDA, 1, 2, rueda = -120)).rueda)
        igual("ñandú", Protocolo.leerInput(Protocolo.input(SESION, Protocolo.EV_TEXTO, texto = "ñandú")).texto)
        rechaza { Protocolo.leerInput(desdeHex("0a10" + hex(SESION) + "1008")) }              // tipo 8
        rechaza { Protocolo.leerInput(desdeHex("0a10" + hex(SESION) + "100218808004")) }      // x > 65535
        rechaza { Protocolo.leerInput(desdeHex("0a10" + hex(SESION) + "10022804")) }          // botón 4
        rechaza { Protocolo.leerInput(desdeHex("0a10" + hex(SESION) + "1004")) }              // rueda 0
        rechaza { Protocolo.leerInput(desdeHex("0a10" + hex(SESION) + "1005")) }              // tecla 0
        rechaza { Protocolo.leerInput(desdeHex("0a10" + hex(SESION) + "100538ff01")) }        // tecla 255
        rechaza { Protocolo.leerInput(desdeHex("0a10" + hex(SESION) + "1007")) }              // texto vacío
        rechaza { Protocolo.leerInput(desdeHex("0a10" + hex(SESION) + "10074201ff")) }        // UTF-8 inválido
        rechaza { Protocolo.leerInput(desdeHex("0a10" + "00".repeat(16) + "1001")) }          // sesión en cero
    }
    prueba("Gestos: toque, toque largo, deslizar y clic derecho") {
        var ahora = 1000L
        val t = Traductor { ahora }
        fun ev(tipo: Int, x: Int = 0, y: Int = 0, boton: Int = 0, rueda: Int = 0, tecla: Int = 0, texto: String = "") =
            t.procesar(Protocolo.leerInput(Protocolo.input(SESION, tipo, x, y, boton, rueda, tecla, texto)))
        igual(null, ev(Protocolo.EV_MOVER, 100, 100))                       // sin botón no hace nada
        igual(null, ev(Protocolo.EV_BAJAR, 32768, 16384, 1))
        ahora += 100
        val toque = ev(Protocolo.EV_SUBIR, 32900, 16400, 1) as Accion.Toque
        igual("0.50 0.25", "%.2f %.2f".format(java.util.Locale.ROOT, toque.x, toque.y))
        ev(Protocolo.EV_BAJAR, 1000, 1000, 1); ahora += 700
        if (ev(Protocolo.EV_SUBIR, 1000, 1000, 1) !is Accion.ToqueLargo) throw AssertionError("se esperaba toque largo")
        ev(Protocolo.EV_BAJAR, 30000, 50000, 1)
        for (y in 49000 downTo 20000 step 1000) ev(Protocolo.EV_MOVER, 30000, y)
        ahora += 300
        val d = ev(Protocolo.EV_SUBIR, 30000, 20000, 1) as Accion.Deslizar
        igual(300L, d.duracionMs)
        if (d.puntos.size < 10) throw AssertionError("recorrido corto: ${d.puntos.size}")
        igual(Accion.Atras, ev(Protocolo.EV_BAJAR, 10, 10, 2))
        igual(null, ev(Protocolo.EV_SUBIR, 10, 10, 2))
        igual(null, ev(Protocolo.EV_SUBIR, 10, 10, 1))                      // soltar sin haber apretado
        igual(Accion.Rueda(0f, 0f, -1f), ev(Protocolo.EV_RUEDA, 0, 0, rueda = -120))
    }
    prueba("Gestos: teclas de Android, atajos con Ctrl y texto") {
        val t = Traductor()
        fun tecla(vk: Int, abajo: Boolean = true) = t.procesar(Protocolo.leerInput(
            Protocolo.input(SESION, if (abajo) Protocolo.EV_TECLA_ABAJO else Protocolo.EV_TECLA_ARRIBA, tecla = vk)))
        igual(Accion.Atras, tecla(0xA6)); igual(Accion.Atras, tecla(0x1B))
        igual(Accion.Inicio, tecla(0xAC)); igual(Accion.Inicio, tecla(0x5B))
        igual(Accion.Recientes, tecla(0x5D))
        igual(Accion.Borrar, tecla(0x08)); igual(Accion.Suprimir, tecla(0x2E)); igual(Accion.Enter, tecla(0x0D))
        igual(Accion.Cursor(-1), tecla(0x25)); igual(Accion.CursorFin, tecla(0x23))
        igual(null, tecla(0xA2)); igual(null, tecla(0xA2))                   // Ctrl con repetición automática
        igual(Accion.Pegar, tecla('V'.code)); igual(Accion.Copiar, tecla('C'.code))
        igual(Accion.SeleccionarTodo, tecla('A'.code)); igual(Accion.Cortar, tecla('X'.code))
        tecla(0xA2, abajo = false)
        igual(Accion.Texto("v"), tecla('V'.code))                            // visor viejo: letras como teclas
        tecla(0x10); igual(Accion.Texto("V"), tecla('V'.code)); tecla(0x10, abajo = false)
        igual(null, tecla(0x70))                                             // F1: nada
        igual(Accion.Texto("¿qué?"), t.procesar(Protocolo.leerInput(Protocolo.input(SESION, Protocolo.EV_TEXTO, texto = "¿qué?"))))
    }
    prueba("Edición del campo con foco") {
        igual("holaX mundo" to 5, Edicion.insertar("hola mundo", 4, 4, "X"))
        igual("hola" to 4, Edicion.insertar("hola mundo", 4, 10, ""))
        igual("abc!" to 4, Edicion.insertar("abc", -1, -1, "!"))             // sin cursor: al final
        igual("ab" to 2, Edicion.borrarAtras("abc", 3, 3))
        igual("a" to 1, Edicion.borrarAtras("a😀", 3, 3))         // un emoji entero
        igual("" to 0, Edicion.borrarAtras("", 0, 0))
        igual("bc" to 0, Edicion.borrarAdelante("abc", 0, 0))
        igual("abc" to 3, Edicion.borrarAdelante("abc", 3, 3))
        igual("ac" to 1, Edicion.borrarAtras("abc", 2, 1))                   // selección al revés
        igual("la", Edicion.seleccionado("hola", 99, 2))
        igual("la", Edicion.seleccionado("hola", 2, 4))
        igual("", Edicion.seleccionado("hola", -1, -1))
    }
    prueba("Acceso: contraseña válida, comparación y bloqueo por intentos") {
        igual(true, Acceso.claveValida("ñandú123"))
        igual(false, Acceso.claveValida("corta"))
        igual(false, Acceso.claveValida("x".repeat(129)))
        igual(true, Acceso.iguales(byteArrayOf(1, 2), byteArrayOf(1, 2)))
        igual(false, Acceso.iguales(byteArrayOf(1, 2), byteArrayOf(1, 3)))
        igual(false, Acceso.iguales(byteArrayOf(1), byteArrayOf(1, 2)))
        var ahora = 0L
        val i = Acceso.Intentos { ahora }
        repeat(4) { i.fallo() }
        igual(false, i.bloqueado())
        ahora += Acceso.Intentos.VENTANA_MS                                  // los viejos ya no cuentan
        i.fallo(); igual(false, i.bloqueado())
        repeat(4) { i.fallo() }
        igual(true, i.bloqueado())
        ahora += Acceso.Intentos.BLOQUEO_MS
        igual(false, i.bloqueado())
    }
    prueba("Escala de la pantalla transmitida") {
        igual(1280 to 576, Escala.medida(2400, 1080, 1280))
        igual(576 to 1280, Escala.medida(1080, 2400, 1280))
        igual(720 to 1600, Escala.medida(720, 1600, 1920))                   // no agranda
        igual(16 to 16, Escala.medida(10, 10, 960))
    }
    // ---- Entrada 040: acciones hacia el complemento de control ---------------------------------
    prueba("Acciones en texto: ida y vuelta con el complemento") {
        val todas = listOf(Accion.Toque(0.5f, 0.25f), Accion.ToqueLargo(0f, 1f),
            Accion.Deslizar(listOf(0.1f to 0.9f, 0.2f to 0.5f, 0.3f to 0.1f), 300), Accion.Rueda(0.5f, 0.5f, -1.5f),
            Accion.Atras, Accion.Inicio, Accion.Recientes, Accion.Texto("ñandú 😀 a b"), Accion.Borrar, Accion.Suprimir,
            Accion.Enter, Accion.Cursor(-3), Accion.CursorInicio, Accion.CursorFin, Accion.SeleccionarTodo,
            Accion.Copiar, Accion.Cortar, Accion.Pegar)
        for (a in todas) igual(a, CodigoAccion.decodificar(CodigoAccion.codificar(a)))
    }
    prueba("Acciones en texto inválidas se descartan") {
        for (t in listOf("", "toque", "toque 0.5", "toque 1.5 0.5", "toque NaN 0.5", "toque 0.5 0.5 9", "largo -0.1 0",
                "rueda 0.5 0.5 0", "rueda 0.5 0.5 11", "deslizar 300 0.1 0.1", "deslizar 300 0.1 0.1 0.2",
                "deslizar 10 0.1 0.1 0.2 0.2", "deslizar 99999 0.1 0.1 0.2 0.2", "cursor", "cursor 5000",
                "texto ", "texto " + "x".repeat(65), "atras 1", "formatear", "x".repeat(5000),
                "deslizar 300 " + List(402) { "0.5" }.joinToString(" ")))
            igual(null, CodigoAccion.decodificar(t))
    }
    prueba("FEATURE_FLOW: negociación, versión anterior y bits desconocidos") {
        val p = Protocolo.solicitud(SESION, 123456789, 7, funciones = Protocolo.FEATURE_FLOW)
        igual("3001", hex(p).takeLast(4))
        igual(1, Protocolo.leerSolicitud(p).funciones)
        igual(0, Protocolo.leerSolicitud(Protocolo.solicitud(SESION, 123456789, 7)).funciones)
        val a = Protocolo.aceptacion(SESION, 1, funciones = 1)
        igual("2001", hex(a).takeLast(4))
        igual(1, Protocolo.leerAceptacion(a + Protocolo.codificar(4 to 3)).funciones)
        igual(0, Protocolo.leerAceptacion(a + Protocolo.codificar(4 to 2)).funciones)
        rechaza { Protocolo.leerSolicitud(p + Protocolo.codificar(6 to "mal")) }
    }
    prueba("VIDEO_ACK acumulativo, secuencia cero de Windows y CURSOR") {
        val prefijo = "0a100102030405060708090a0b0c0d0e0f10"
        igual(prefijo, hex(Protocolo.videoAck(SESION, 0)))
        val ack = Protocolo.videoAck(SESION, 300)
        igual(prefijo + "10ac02", hex(ack))
        val cursor = Protocolo.cursor(SESION, 2, 65535, 300, true)
        igual(prefijo + "100218ffff0320ac022801", hex(cursor))
        val lector = Protocolo.Lector()
        lector.agregar(Protocolo.trama(11, ack) + Protocolo.trama(12, cursor))
        igual(300L, Protocolo.leerVideoAck(lector.siguiente()!!.second).second)
        val c = Protocolo.leerCursor(lector.siguiente()!!.second)
        check(c.sesion.contentEquals(SESION) && c.forma == 2 && c.x == 65535 && c.y == 300 && c.visible)
        check(!Protocolo.leerCursor(Protocolo.cursor(SESION, 0, 0, 0, false)).visible)
    }
    prueba("Flujo: sesiones, campos y coordenadas inválidos") {
        rechaza { Protocolo.leerVideoAck(Protocolo.codificar(1 to ByteArray(16))) }
        rechaza { Protocolo.leerVideoAck(Protocolo.codificar(1 to SESION, 2 to "X")) }
        val fijo = Protocolo.codificar(1 to SESION) + desdeHex("1500000000")
        rechaza { Protocolo.leerVideoAck(fijo) }
        rechaza { Protocolo.leerCursor(fijo) }
        for (campo in listOf(2 to 16, 3 to 65536, 4 to 65536, 5 to 2))
            rechaza { Protocolo.leerCursor(Protocolo.codificar(1 to SESION, campo)) }
        rechaza { Protocolo.leerCursor(Protocolo.codificar(1 to byteArrayOf(1))) }
        check(runCatching { Protocolo.videoAck(SESION, -1) }.isFailure)
        check(runCatching { Protocolo.cursor(SESION, -1, 0, 0, true) }.isFailure)
    }
    prueba("Ventana de 2 a 8, acuses futuros y vencimiento a los 4 s") {
        val t = ControlTasa(8000, 0)
        for (i in 1L..8L) {
            igual(ControlTasa.Paso.ENVIAR, t.paso(i))
            t.enviado(i, i, 1000)
        }
        t.acuse(9, 10)
        t.acuse(8, 2)
        igual(ControlTasa.Paso.ESPERAR, t.paso(11))
        t.acuse(7, 100)
        igual(ControlTasa.Paso.ENVIAR, t.paso(500))
        t.enviado(9, 500, 1000)
        igual(ControlTasa.Paso.ESPERAR, t.paso(500))
        t.acuse(7, 4000)
        igual(ControlTasa.Paso.ESPERAR, t.paso(4099))
        igual(ControlTasa.Paso.RECUPERAR, t.paso(4100))
        igual(ControlTasa.Paso.ENVIAR, t.paso(4101))
        check(runCatching { t.enviado(9, 4200, 1) }.isFailure)
        check(runCatching { t.enviado(10, 4200, -1) }.isFailure)
        check(runCatching { ControlTasa(0, 0) }.isFailure)
    }
    prueba("Tasa: 400 ms de cola, recuperación gradual y techo") {
        val t = ControlTasa(8000, 0)
        t.enviado(0, 0, 1); t.acuse(0, 50)
        igual(8000, t.evaluar(1000))
        t.enviado(1, 1000, 1000); t.acuse(1, 1450)
        igual(6800, t.evaluar(2000))
        for (i in 2L..5L) {
            t.enviado(i, i * 1000, 1000); t.acuse(i, i * 1000 + 50)
            t.evaluar((i + 1) * 1000)
            if (i == 3L) igual(7480, t.kbps)
        }
        igual(8000, t.kbps)
    }
    prueba("Tasa: la entrega acumulada protege la calidad y se respeta el mínimo") {
        val t = ControlTasa(8000, 0)
        t.enviado(0, 0, 1); t.acuse(0, 50); t.evaluar(1000)
        t.enviado(1, 1000, 500000); t.enviado(2, 1010, 500000); t.acuse(2, 1450)
        igual(7200, t.evaluar(2000))
        for (i in 3L..30L) {
            val ahora = (i - 1) * 1000
            t.enviado(i, ahora, 1000); t.acuse(i, ahora + 500); t.evaluar(ahora + 1000)
        }
        igual(1000, t.kbps)
    }
    val fila = mapOf("codigo" to 123456789, "nombre" to "Óptica", "alias" to "Caja", "en_linea" to true,
        "bateria" to 0, "cargando" to false, "tiene_clave" to true, "vinculado" to true, "extra" to "nuevo")
    prueba("Equipos v2: solo propios, búsqueda, batería nula y lista vacía") {
        val e = Equipo.leer(2, listOf(fila, fila + ("vinculado" to false))).single()
        check(e.tieneClave && e.enLinea && e.bateria == 0 && e.cargando == false)
        check(e.coincide("óPT") && e.coincide("caja") && e.coincide("123 456") && !e.coincide("otro"))
        igual(null, Equipo.leer(2, listOf(fila + ("bateria" to null))).single().bateria)
        igual(0, Equipo.leer(2, emptyList()).size)
        igual(500, Equipo.leer(2, List(500) { fila + ("codigo" to 100000000 + it) }).size)
    }
    prueba("Equipos v2: rechaza IDs, versiones, tipos, duplicados y batería inválidos") {
        for (campo in listOf("codigo" to "123456789", "codigo" to 1, "en_linea" to 1, "tiene_clave" to null,
                "bateria" to -1, "bateria" to 101, "cargando" to 0, "vinculado" to null, "nombre" to 2))
            check(runCatching { Equipo.leer(2, listOf(fila + campo)) }.isFailure)
        check(runCatching { Equipo.leer(1, listOf(fila)) }.isFailure)
        check(runCatching { Equipo.leer(2, listOf(fila, fila)) }.isFailure)
        check(runCatching { Equipo.leer(2, List(501) { fila }) }.isFailure)
    }
    prueba("Clave de acceso: un solo campo, caracteres especiales y borrado") {
        for (valor in listOf("", "  prueba\"\\ñ  ", "ñ".repeat(64), "🔑".repeat(32))) {
            check(Acceso.pedido(valor) == mapOf("clave" to valor))
        }
    }
    prueba("Clave de acceso: rechaza controles, UTF-16 inválido y exceso de bytes UTF-8") {
        for (valor in listOf("corta", "x".repeat(129), "ñ".repeat(65), "🔑".repeat(33),
                "pruebas\u0000", "pruebas\n", "pruebas\t", "pruebas\u007f", "pruebas\u0085",
                "pruebas\ud800", "pruebas\udc00")) {
            check(!Acceso.claveValida(valor))
            check(runCatching { Acceso.pedido(valor) }.exceptionOrNull() is IllegalArgumentException)
        }
    }
    prueba("Clave de acceso: reintentos y respuestas anteriores a otro cambio") {
        for (estado in listOf(200, 403)) {
            check(Acceso.confirmado(estado, "A", "A"))
            check(Acceso.confirmado(estado, null, null))
            check(!Acceso.confirmado(estado, "A", "B"))
            check(!Acceso.confirmado(estado, "A", null))
            check(!Acceso.confirmado(estado, null, "B"))
        }
        for (estado in listOf(201, 400, 401, 429, 503)) {
            check(!Acceso.confirmado(estado, "A", "A"))
            check(!Acceso.confirmado(estado, null, null))
        }
    }
    prueba("Instalación: todos los roles, sesión breve durante la descarga y reintento") {
        igual(600_000L, Instalacion.REINTENTO_MS)
        for (rol in ClienteRelay.Rol.values()) {
            igual(rol == ClienteRelay.Rol.NINGUNO, Instalacion.permitida(rol, 3, 3))
            check(!Instalacion.permitida(rol, 3, 4))
        }
        val cliente = ClienteRelay({ error("No se debe conectar") }, ByteArray(32), "0.5.1", object : ClienteRelay.Oyente {})
        var veces = 0
        check(!cliente.siLibre(1) { veces++ })
        check(cliente.siLibre(0) { veces++ })
        igual(1, veces)
    }
    prueba("Historial: versión de Main.kt, cuatro visibles y orden de versión y hora argentina") {
        val entradas = Historial.entradas
        igual(System.getProperty("kairos.version"), entradas.first().version)
        igual(4, Historial.VISIBLES)
        check(entradas.size >= 8 && entradas.all { it.resumen.isNotBlank() })
        val formato = java.time.format.DateTimeFormatter.ofPattern("dd/MM/uuuu HH:mm")
            .withResolverStyle(java.time.format.ResolverStyle.STRICT)
        for ((nueva, anterior) in entradas.zipWithNext()) {
            check(Paquete.masNueva(nueva.version, anterior.version))
            check(java.time.LocalDateTime.parse(nueva.fechaHora, formato) >
                java.time.LocalDateTime.parse(anterior.fechaHora, formato))
        }
    }
    prueba("Versiones numéricas: nueva, igual, anterior e inválidas") {
        check(Paquete.masNueva("0.10.0", "0.9.99"))
        check(!Paquete.masNueva("0.5.0", "0.5.0"))
        check(!Paquete.masNueva("0.5.9", "0.5.10"))
        for (v in listOf("", "1", "0.5", "1..2", "1.-1.0", "1.0.0x", "1.0.0.1", "1.99999999999.0"))
            check(runCatching { Paquete.masNueva(v, "0.5.0") }.isFailure)
    }
    prueba("Descarga: SHA-256, truncamiento, exceso y alteración") {
        val hash = "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
        val p = Paquete("0.5.1", hash, 3)
        val copia = java.io.ByteArrayOutputStream()
        p.verificar("abc".byteInputStream(), copia)
        igual("abc", copia.toString("UTF-8"))
        for (datos in listOf("", "ab", "abcd", "abd")) check(runCatching { p.verificar(datos.byteInputStream()) }.isFailure)
        check(runCatching { Paquete("0.5.1", "x".repeat(64), 3) }.isFailure)
        check(runCatching { Paquete("0.5.1", hash, 0) }.isFailure)
    }
    println("$pruebas pruebas, $fallas fallas")
    exitProcess(if (fallas == 0) 0 else 1)
}
