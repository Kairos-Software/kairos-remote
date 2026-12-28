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
        rechaza { Protocolo.Lector().agregar(byteArrayOf(0x4B, 0x52, 1, 11)) }      // tipo desconocido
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
    println("$pruebas pruebas, $fallas fallas")
    exitProcess(if (fallas == 0) 0 else 1)
}
