# Protocolo de aplicación Kairos · versión 1

Protocolo propio de Kairos Remote (decisión 013). Viaja siempre dentro de TLS 1.3 (Mbed TLS, pendiente de integrar). Este documento define únicamente el encuadre de mensajes. El contenido de cada tipo se definirá con Protocol Buffers (nanopb) a medida que se implemente.

## Cabecera fija de 8 bytes

| Byte | Campo | Valor |
|---|---|---|
| 0–1 | Marca | `K` `R` (0x4B 0x52) |
| 2 | Versión | 1 |
| 3 | Tipo | ver tabla siguiente |
| 4–7 | Longitud de la carga | entero sin signo big-endian, máximo 4 MiB |

Reglas del decodificador (`kr_frame_decode_header`):
- Rechaza en cuanto un byte disponible es inválido, sin esperar la cabecera completa. Así una conexión que no habla Kairos se corta enseguida.
- Con una cabecera parcial válida devuelve `KR_NEED_MORE` y no modifica la salida.
- Nunca lee fuera del búfer recibido. Una longitud mayor que 4 MiB se rechaza antes de reservar memoria.
- Una versión distinta de 1 se rechaza. Los cambios incompatibles suben la versión.

## Tipos

| Valor | Tipo | Uso previsto |
|---|---|---|
| 1 | HELLO | Presentación de la instalación ante el servicio (token del registro central) |
| 2 | SESSION_REQUEST | El técnico solicita una sesión e indica los permisos pedidos |
| 3 | SESSION_ACCEPT | El receptor acepta y concede permisos concretos |
| 4 | SESSION_REJECT | El receptor rechaza. Ningún dato de pantalla se envía antes de aceptar |
| 5 | VIDEO | Fotograma VP8 codificado |
| 6 | CLOSE | Fin de sesión desde cualquiera de los dos extremos |

Conocer el ID público no autoriza nada. Toda sesión requiere SESSION_ACCEPT explícito del receptor.
