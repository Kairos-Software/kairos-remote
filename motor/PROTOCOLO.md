# Protocolo de aplicación Kairos · versión 1

Protocolo propio de Kairos Remote (decisión 013). Viaja dentro de TLS 1.3 (Mbed TLS en la app, `ssl` de Python en el relay). Solo hacia 127.0.0.1 se permite sin cifrar, para pruebas. Este documento define únicamente el encuadre de mensajes. El contenido de cada tipo se definirá con Protocol Buffers (nanopb) a medida que se implemente.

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
| 7 | WELCOME | El relay aceptó el HELLO: informa el ID del equipo y cada cuántos segundos enviar PING (entrada 031) |
| 8 | PING | Señal de vida sin carga. La app la envía cada `ping_interval` s y el relay la responde (entrada 031) |
| 9 | INPUT | Evento de mouse o teclado del técnico (`InputEvent`). Solo con el permiso de control (entrada 037) |
| 10 | CLIPBOARD | Texto del portapapeles en cualquier sentido (`Clipboard`). Solo con el permiso de portapapeles (entrada 037) |
| 11 | VIDEO_ACK | El técnico confirma el último VIDEO que mostró (`VideoAck`). Solo con `FEATURE_FLOW` negociado (entrada 041) |
| 12 | CURSOR | Forma y posición del puntero del receptor (`Cursor`). Solo con `FEATURE_FLOW` negociado (entrada 041) |
| 13 | CHAT | Texto plano UTF-8 en ambos sentidos con `FEATURE_CHAT` |
| 14 | FILE | Transferencia en ambos sentidos con `FEATURE_FILES` y `PERMISSION_FILES` |
| 15 | MONITORS | Lista del asistido y selección del técnico con `FEATURE_MONITORS` |
| 16 | PRIVACY | Solicitud, vigilancia y estado con `FEATURE_PRIVACY` y CONTROL |
| 17 | SYSTEM | Acciones de Windows y resultado con `FEATURE_SYSTEM` y CONTROL |
| 18 | SETTINGS | Preferencias dentro de una sesión con `FEATURE_SETTINGS` y CONTROL |
| 19 | PRECHAT | Conversación independiente entre dos conexiones con `KR_CAP_PRECHAT` |

Motivos de rechazo (`SessionReject.reason`): 0 sin motivo, 1 rechazada, 2 sin respuesta, 3 ocupado, 4 bloqueado, 5 **no conectado** (agregado en la entrada 031; el relay no distingue «no existe» de «no está conectado») y 6 **contraseña incorrecta** (entrada 037).

## Sesión a través del relay (entrada 031)

Implementación: `relay/servidor.py` (servidor) y `app_windows/src/sesion.cpp` (app).

1. La app abre una conexión TLS 1.3 al relay (por defecto, el servidor del panel en el puerto 8443) y envía HELLO con su token. Si el equipo existe y está activo, recibe WELCOME; si no, el relay corta sin responder.
2. El técnico envía SESSION_REQUEST con 16 bytes aleatorios como identificador de sesión, el ID de destino y los permisos. El relay reemplaza `technician_name` por el ID verificado del técnico y el nombre de su equipo y lo reenvía al destino.
3. El destino responde SESSION_ACCEPT (los permisos concedidos se recortan a los pedidos y deben incluir ver) o SESSION_REJECT. A los 60 s sin respuesta, el técnico recibe SESSION_REJECT (sin respuesta) y el destino CLOSE.
4. Con la sesión aceptada, el destino envía VIDEO (VP8, 10 cuadros por segundo, un cuadro clave cada 3 s como máximo) y el relay lo reenvía al técnico sin modificarlo.
5. CLOSE de cualquiera de los dos termina la sesión; un corte de red produce CLOSE (error) en el otro extremo.

Los mensajes de una sesión que ya terminó o que no es propia se ignoran. Una trama mal formada corta solo la conexión de quien la envió.

Conocer el ID público no autoriza nada. Toda sesión requiere SESSION_ACCEPT explícito del receptor.

### Sesiones simultáneas (053)

HELLO agrega `capabilities` (campo 4, varint uint32). El bit 1 (`KR_CAP_MULTI_SESSION = 1`) indica que la aplicación puede manejar varias sesiones en su conexión. La omisión equivale a cero. Se ignoran los bits desconocidos. Windows 0.8.0 anuncia esta capacidad. Windows hasta 0.7.0 y Android 0.5.0 conservan una sola sesión. La capacidad es independiente en cada extremo y no participa en la intersección de `features` de SESSION_REQUEST y SESSION_ACCEPT.

El relay cuenta las solicitudes pendientes y las sesiones aceptadas de ambos roles. Admite hasta 16 por conexión con el bit activo y una en las demás. Si alguna de las dos conexiones está llena o ya existe el mismo par dirigido técnico → receptor, responde SESSION_REJECT (OCUPADO) y registra ocupado. Se mantiene el máximo de 10 solicitudes por minuto. Cada sesión usa su propio identificador de 16 bytes, permisos, funciones, plazos, control de flujo y cola de archivos. CLOSE libera solo esa sesión. Una desconexión o la sustitución de una conexión por un HELLO válido del mismo equipo termina todas las sesiones de la conexión anterior.

Solo al reenviar SESSION_ACCEPT a un técnico con capacidad múltiple, el relay puede añadir `receiver_name` (campo 5, bytes UTF-8, hasta 128 bytes sin caracteres de control). Toma el alias o el nombre registrado en el panel e ignora cualquier nombre recibido en esa respuesta. Sin nombre el visor utiliza los datos de Mis equipos o el ID. No cambia la versión del protocolo.

Los límites por segundo se aplican por sesión y emisor. Además, cada conexión múltiple tiene topes globales de 1600 INPUT, 960 VIDEO_ACK, 960 CURSOR y 120 mensajes de escritorio en conjunto. También cuentan para esos topes las tramas tardías y ajenas. En conexiones simples los topes globales coinciden con los de una sesión. Exceder cualquiera de los límites corta la conexión.

## Control, portapapeles y acceso con contraseña (entrada 037)

Decisión del propietario (entrada 037): además de ver, el técnico puede **controlar** el equipo con mouse y teclado, compartir el **portapapeles** y entrar **sin confirmación** si conoce la contraseña de acceso que se configuró en ese equipo.

**Permisos.** Hasta Windows 0.5.x el técnico pide `VIEW | CONTROL | CLIPBOARD` (7). Con «Aceptar» el receptor concede lo pedido; con «Solo ver», solo VIEW. El relay recorta lo concedido a lo pedido y guarda ambos en el historial.

**INPUT (9)**, del técnico al receptor:
- El relay solo lo reenvía con la sesión activa, desde el técnico y con CONTROL concedido. El receptor lo vuelve a comprobar y descarta lo demás.
- Las coordenadas van de 0 a 65535 sobre la imagen que manda el receptor, así no dependen de la resolución del técnico.
- Las teclas usan el código de tecla virtual de Windows: VK_*, de 1 a 254.
- `KIND_TEXT` lleva caracteres ya compuestos (hasta 64 bytes de UTF-8), por ejemplo desde el teclado de un celular.
- El receptor descarta los valores fuera de rango.
- Carga máxima de la trama: 4096 bytes. El relay corta a quien supere 400 tramas INPUT por segundo en una sesión.

**CLIPBOARD (10)**, en cualquier sentido:
- Solo se reenvía con CLIPBOARD concedido.
- Lleva texto de hasta 262144 bytes de UTF-8; la carga de la trama puede ocupar hasta 262200 bytes.
- Cada app lo envía cuando cambia su portapapeles durante la sesión, y no reenvía lo que acaba de recibir.

**Acceso sin confirmación:**
- **Configuración en el receptor:** en el equipo asistido se activa «Acceso sin confirmación» y se elige una contraseña de al menos 8 caracteres. El equipo guarda solo la prueba derivada de la contraseña (con DPAPI en Windows), nunca la contraseña.
- **La prueba:** el técnico escribe la contraseña y su app envía en `SessionRequest.access_proof` el valor PBKDF2-HMAC-SHA256(contraseña en UTF-8, sal `kairos-remote/acceso/v1/<ID de destino en decimal>`, 100000 iteraciones), de 32 bytes. Como la sal incluye el ID, la misma contraseña da pruebas distintas en cada equipo.
- **El relay:** reenvía la prueba sin registrarla en logs ni en la base. El relay es parte del servicio propio: quien lo opere podría repetir una prueba, lo mismo que con el resto del tráfico, porque el TLS termina en el relay. Está anotado como límite hasta el cifrado de punta a punta.
- **Prueba correcta:** el receptor compara en tiempo constante y, si coincide, acepta solo, sin preguntar, con los permisos pedidos. Muestra igual el indicador de sesión con «Finalizar».
- **Prueba incorrecta:** el receptor responde SESSION_REJECT con el motivo 6. Tras 5 fallos en 10 minutos ignora las pruebas durante 10 minutos y responde siempre con el motivo 6.
- **Sin prueba:** el receptor pregunta como siempre.

Vectores de prueba (PBKDF2, 100000 iteraciones, 32 bytes):

| Contraseña | ID de destino | access_proof |
|---|---|---|
| `Clave-Prueba-2026` | 960833734 | `c2b0980d4e38dfe89f87cf6f7ea539e3e323e5ddca0c7a31b90ae2ff70621811` |
| `ñandú 123` (UTF-8) | 123456789 | `6a2038f2a0294e35e3cd12e27857d6305247396cc3b085f59da8bfcb43f4e341` |

## Android como equipo asistido (entrada 038)

**`SessionAccept.platform` (campo 3).** El receptor informa su sistema: 0 sin indicar (versiones anteriores, se trata como Windows), 1 Windows, 2 Android. Un valor mayor se lee como 0, no es un error. El relay lo reenvía al técnico con los permisos ya recortados.

**Teclado hacia Android.** Con `platform = 2`, el visor de Windows manda los caracteres que se pueden imprimir como `KIND_TEXT` (lo que escribe la persona, con su distribución de teclado) y como `KEY_DOWN`/`KEY_UP` solo las teclas que no escriben un carácter. Android interpreta:

| Tecla virtual | En Android |
|---|---|
| `VK_ESCAPE` (0x1B), `VK_BROWSER_BACK` (0xA6) | Atrás |
| `VK_LWIN` (0x5B), `VK_RWIN` (0x5C), `VK_BROWSER_HOME` (0xAC) | Inicio |
| `VK_APPS` (0x5D) | Aplicaciones recientes |
| `VK_BACK` (0x08), `VK_DELETE` (0x2E) | Borra antes o después del cursor en el campo con foco |
| `VK_RETURN` (0x0D) | Acción del teclado (Enviar, Buscar, Siguiente) o salto de línea |
| Flechas, `VK_HOME`, `VK_END` | Mueven el cursor en el campo con foco |
| `Ctrl` + `A`, `C`, `X`, `V` | Seleccionar todo, copiar, cortar y pegar en el campo con foco |

**Mouse hacia Android.** Clic izquierdo: toque (mantenido más de medio segundo, toque largo). Arrastrar con el botón izquierdo: deslizar el dedo por el mismo recorrido. Clic derecho: Atrás. Rueda: desplazamiento vertical en el punto del puntero. El movimiento sin botón no hace nada.

**Pantalla.** Android manda VP8 de su pantalla escalada (lado mayor de 960 a 1920 píxeles según la calidad elegida, múltiplos de 16) y vuelve a empezar con un cuadro clave cuando gira el teléfono, con el nuevo ancho y alto. El técnico ajusta el visor a cada cuadro.

**Consentimiento.** Android exige que la persona confirme la captura de pantalla en el teléfono en cada sesión (ventana del sistema), también con la contraseña correcta. Sin esa confirmación, el teléfono responde SESSION_REJECT (rechazada).

## Fluidez: acuse de video y puntero aparte (entrada 041)

**Negociación.** `SessionRequest.features` (campo 6) dice qué funciones nuevas entiende el técnico y `SessionAccept.features` (campo 4) cuáles acepta el receptor. Desde la entrada 051 se conocen `FEATURE_FLOW = 1`, `FEATURE_FILES = 2` y `FEATURE_CHAT = 4`. Los bits desconocidos se descartan y no son error. El relay reenvía la solicitud con `pedidas & conocidas` y la aceptación con `pedidas & aceptadas & conocidas`, y guarda ese valor en la sesión. **Nunca** reenvía VIDEO_ACK ni CURSOR en una sesión sin `FEATURE_FLOW`: las apps 0.4.x (Windows y Android) cortan la conexión ante un tipo de trama que no conocen.

**Android 0.5.0 (entrada 050).** Negocia el mismo bit en ambos sentidos. La app identifica la salida de MediaCodec por la marca de tiempo presentada en la textura del visor y recién ahí confirma la secuencia, incluido el cero inicial de Windows. El cursor se redibuja independientemente con el mismo encuadre y zoom. El teléfono táctil asistido envía un CURSOR oculto al aceptar porque MediaProjection no ofrece coordenadas globales del puntero. Sin negociación no hay mensajes 11 ni 12 y se conserva la clave periódica de 3 s.

**VIDEO_ACK (técnico → receptor).** Después de dibujar un cuadro, el técnico envía su `sequence`. Es acumulativo. El receptor sigue enviando mientras haya menos de **8 en vuelo** y el VIDEO más viejo sin acuse no supere el **plazo de la ruta**: su retardo mínimo medido más 220 ms (entre 220 y 900 ms; entrada 048). Android admite siempre hasta dos en vuelo, frena la entrada del codificador al llenarse la ventana y espera como máximo 4 s antes de reiniciarla con una clave. Windows puede enviar uno más tras 1,5 s de espera. En ambas plataformas, si pasan **4 s** sin ningún acuse, ese cuadro va como fotograma clave, por si el relay descartó alguno. Así la imagen nunca se atrasa más que la red: si no da abasto, bajan los cuadros por segundo en vez de acumularse segundos de video en el relay o en TCP. Con el flujo **no hay fotogramas clave periódicos** (entrada 048: cada 20 s borraban la nitidez de una pantalla quieta).

**Ajuste de calidad (entrada 048, `app_windows/src/flujo.h`).** Con los acuses, el receptor mide el retardo de cada cuadro (envío → acuse), su mínimo reciente y los bytes confirmados por segundo. Cada segundo:
- **Baja** si hay cola: retardo medio más de 180 ms por encima del mínimo, o la ventana frenó más de medio segundo con más de 70 ms de cola. Baja a lo que la red ya entrega (con 10 % de margen), pero como mucho un 15 % por vez y nunca por debajo de 1000 kb/s.
- **Sube** cuando no hay cola: tras 2 segundos, un 10 % (al menos 250 kb/s), hasta la elegida en Ajustes.
- El mínimo se renueva cada 10 s, como mucho 20 ms por vez: una cola larga no pasa a parecer normal.

(Hasta la 047 se bajaba un 30 % cada vez que la ventana frenaba más de un tercio de las vueltas: un visor lento —HALFTONE costaba ~29 ms por cuadro— o un cuadro grande alcanzaban para llegar al mínimo y al 50 % de resolución, también en una misma red.)

**Resolución en Windows.** Desde la entrada 048 el receptor manda siempre su resolución completa, salvo pantallas de más de ~4,2 Mpx (4K), que se achican al 75 % o al 50 % para que cada cuadro no tarde demasiado. El técnico acepta cualquier tamaño en medio de la sesión (entrada 046): cada cambio empieza con un fotograma clave y INPUT y CURSOR siguen en 0..65535 sobre la imagen.

**Refinamiento en Windows (entradas 045 y 048).** Cuando la imagen se queda quieta, el receptor reenvía la misma imagen tres veces: a los 120 ms con la calidad normal y a los 350 y 800 ms con el cuantizador acotado (24 y 12), así el texto queda nítido aunque la red sea lenta. Un cambio chico (hasta 40 filas: el cursor de texto, un reloj, lo que se escribe) no reinicia el refinamiento; lo cambiado se vuelve a refinar enseguida.

**CURSOR (receptor → técnico).** Con el flujo, el receptor deja de dibujar el puntero dentro de la imagen y manda su forma y posición (0 a 65535 sobre el ancho y el alto de la imagen) cada vez que cambian, revisando cada 15 ms. El técnico pone esa forma a su propio puntero sobre la imagen, que así responde en el acto. Dibuja el puntero remoto cuando no está moviendo el suyo, por ejemplo si la persona del otro lado mueve el mouse.

| `shape` | Forma | `shape` | Forma |
|---|---|---|---|
| 0 | Flecha (o forma propia de una aplicación) | 7 | Redimensionar horizontal |
| 1 | Texto (I) | 8 | Redimensionar diagonal ↘ |
| 2 | Mano | 9 | Redimensionar diagonal ↗ |
| 3 | Espera | 10 | Mover |
| 4 | Trabajando en segundo plano | 11 | No permitido |
| 5 | Cruz | 12 | Ayuda |
| 6 | Redimensionar vertical | 13 | Flecha hacia arriba |

Los valores 14 y 15 están reservados. Un valor mayor que 15, o una coordenada mayor que 65535, invalida el mensaje.

**Cola del relay.** El relay descarta los VIDEO no clave cuando el técnico tiene más de **768 KiB** pendientes (antes 3 MiB, unos 6 s a 4 Mb/s). Lo hace hasta el próximo fotograma clave; con el flujo, ese descarte casi nunca hace falta. Un CURSOR se descarta si el técnico tiene más de 256 KiB pendientes. Más de 240 VIDEO_ACK o 240 CURSOR por segundo de un emisor en una sesión cortan la conexión.

## Herramientas de sesión en Windows 0.6.0 (051)

Windows 0.6.0 pide permisos 15 y funciones 7. En la aceptación manual, «Transferir archivos» empieza desactivado. «Solo ver» deja únicamente el permiso VIEW. Una contraseña válida concede lo pedido y compatible. FILE exige, además de VIEW, el permiso 8 y la función 2 en la intersección de ambos extremos. CHAT exige VIEW y la función 4. Ambos equipos validan el identificador y la sesión activa. Windows 0.5.x y Android 0.5.0 entienden la máscara de permisos, ignoran las funciones nuevas y nunca reciben 13 ni 14.

**CHAT** usa `Chat` con `session_id` de 16 bytes y `text` de 1 a 2000 puntos de código UTF-8, hasta 8000 bytes, sin NUL ni interpretación HTML. La carga completa admite 8064 bytes.

**FILE** usa `FileTransfer`. Campos protobuf 1 a 6 en orden de definición: `session_id`, `id`, `op`, `offset`, `data` y `parent`. Carga máxima de 32832 bytes. El emisor elige identificadores crecientes, impares para el técnico y pares para el asistido. Un objeto en curso por sentido. El identificador de cada respuesta es el del objeto original.

| op | Significado | Campos y transición |
|---|---|---|
| 1 | DIR | `data` es un nombre. Crea una carpeta nueva y responde DONE. |
| 2 | BEGIN | `data` es un nombre y `offset` el tamaño en bytes, de 0 a 2 GiB inclusive. Responde ACK 0. |
| 3 | DATA | `offset` debe coincidir con lo ya escrito. `data` contiene de 1 a 32768 bytes sin exceder el tamaño declarado. Responde ACK con el próximo desplazamiento. |
| 4 | END | `data` contiene 32 bytes de SHA-256. Solo confirma si la longitud y el resumen coinciden y el archivo quedó guardado. |
| 5 | ACK | Autoriza el siguiente bloque o END. Un único bloque en tránsito por sentido. |
| 6 | DONE | Objeto guardado. Habilita el siguiente elemento del lote. |
| 7 | CANCEL | Error o cancelación de cualquiera de las partes. Descarta el parcial y detiene el lote. |

Solo DIR y BEGIN llevan `parent`, con cero para la raíz o el identificador de una carpeta ya creada por ese emisor. Se valida cada nombre UTF-8 como un componente de Windows. Se rechazan rutas, nombres reservados, puntos de reanálisis y entradas fuera de orden. Por sesión y sentido se admiten 4 GiB declarados y 4096 elementos. La app cancela tras 30 segundos sin avance. El hilo de archivos usa la misma conexión que el video, sin esperar el disco en el hilo de red. El relay comprueba la sesión, las capacidades y los tamaños, y conserva el contenido de la trama. TLS termina en el relay. El SHA comprueba integridad de la copia y no autentica al intermediario.

**Nota**. El UUID del historial es `UUID(bytes=session_id)` en el mismo orden de bytes. Tras una sesión aceptada, el técnico puede enviar `POST /api/v1/sesiones/nota` por HTTPS con su token. No hace falta otra trama del relay.

## Escritorio de Windows 0.7.0 (052)

Windows pide permisos 15 y funciones 63. Se incorporan `FEATURE_MONITORS = 8`, `FEATURE_PRIVACY = 16` y `FEATURE_SYSTEM = 32`. Cada bit se negocia por separado. Sin su bit común se oculta el control y se omite la trama. El relay verifica la sesión activa, sus participantes, la dirección, VIEW y, para 16 y 17 en ambos sentidos, CONTROL. El destinatario vuelve a validar. Windows 0.6.0 y Android 0.5.0 siguen con la principal y sin estas tramas.

Las tres tramas usan `Desktop` de hasta 192 bytes, con los campos protobuf `session_id` (1, 16 bytes, no todos cero), `op` (2), `selected` (3), `revision` (4) y `rectangles` (5). Los campos 3 a 5 solo se usan para MONITORS. El relay admite hasta 30 tramas de escritorio en conjunto por segundo, sesión y emisor.

| Trama | Técnico → asistido | Asistido → técnico |
|---|---|---|
| MONITORS | 2 seleccionar índice en la revisión indicada | 1 lista, revisión e índice actual |
| PRIVACY | 3 activar, 4 desactivar, 5 mantener | 6 apagada, 7 activa, 8 no disponible, 9 no permitida |
| SYSTEM | 10 bloquear, 11 cerrar sesión de Windows | 12 bloqueo solicitado, 13 cierre solicitado, 14 error |

**Pantallas.** La lista contiene de 1 a 16 rectángulos de 8 bytes cada uno. Cada rectángulo se codifica como cuatro enteros con signo de 16 bits en orden de red (`>hhhh`), izquierda, arriba, derecha y abajo, con los dos últimos extremos excluidos. Deben tener ancho y alto positivos. El orden define el índice desde 1 y marca como principal únicamente la primera, con origen (0, 0). El índice 0 representa todo el escritorio virtual. La revisión es un uint32 distinto de cero. El asistido envía la lista después de SESSION_ACCEPT y al cambiar la configuración, con la principal seleccionada. Confirma cada selección válida con la lista actualizada. La selección nunca lleva rectángulos. El relay y el asistido descartan índices fuera de la lista o revisiones anteriores.

Al cambiar de área se reinician captura y codificador con un cuadro clave, incluso si ambas pantallas miden lo mismo. La secuencia de video sigue creciendo. INPUT y CURSOR usan 0 a 65535 sobre esa área, con independencia del escalado a unos 4,2 Mpx. El puntero fuera del área se informa oculto.

**Privacidad.** El visor manda 5 cada segundo mientras tenga confirmación de estado 7. Solo 3 puede activar. El asistido cancela la solicitud de esa sesión al cortar, perder control, desactivar la preferencia, cambiar pantallas o pasar 5 s sin actividad válida del técnico (mantenimiento, entrada o acuse de video). PING del relay no renueva ese plazo. La cubierta y los ganchos permanecen activos mientras quede al menos una solicitud autorizada y vigente. Ante un fallo de exclusión o de los ganchos, devuelve 8. Con la preferencia apagada devuelve 9.

**Sistema.** El visor pide confirmación antes de enviar 11. El asistido solicita el cierre sin forzar el descarte de cambios. Los resultados indican que Windows aceptó o rechazó la solicitud, sin garantizar que todos los programas hayan terminado. El cierre puede cortar la conexión antes de que llegue la respuesta.

## Gestor de archivos de Windows (055)

En SESSION_REQUEST y SESSION_ACCEPT se añade `FEATURE_FILEMANAGER = 64`. Se exige sesión activa, VIEW, FILES (permiso 8) y las funciones comunes 2 y 64. El relay y la app receptora comprueban el sentido. No cambia HELLO. Sin 64 solo se usa 051, incluido el destino predeterminado. Incluso con 64 sigue disponible el envío manual de la barra del asistido.

Se reutiliza FILE (14) con el máximo de 32832 bytes. FileTransfer añade el campo 7, `path` (bytes UTF-8 de la ruta en el asistido, hasta 1036 bytes) y el campo 8, `job` (uint32). El técnico elige un id de orden no nulo por sesión. Las respuestas conservan su id. Se omiten los campos sin uso. Las rutas admiten letra de unidad, dos puntos, barra inversa y componentes válidos, hasta 259 unidades UTF-16. Solo la raíz de unidad termina en barra. Se rechazan rutas UNC o relativas, flujos alternativos, segmentos vacíos, puntos finales, nombres de dispositivo y puntos de reanálisis. Las unidades de red se usan por letra asignada. El servicio valida el sobre y la app comprueba componentes y directorios antes de operar.

| op | Sentido | Contenido |
|---|---|---|
| 8 LIST | Técnico → asistido | path vacío pide unidades y accesos del usuario. Otra ruta pide su contenido. |
| 9 PAGE | Asistido → técnico | offset es el índice inicial desde cero. data contiene las banderas y filas completas. |
| 10 NEXT | Técnico → asistido | Mismo id y offset igual a la siguiente fila esperada. |
| 11 GET | Técnico → asistido | path del archivo o carpeta. Las selecciones múltiples se encolan, una orden por raíz. |
| 12 MKDIR | Técnico → asistido | path del padre y data con el nombre. |
| 13 RENAME | Técnico → asistido | path del elemento y data con un nombre, dentro del mismo padre. |
| 14 TRASH | Técnico → asistido | path del elemento. Solicita Papelera con SHFileOperationW y FOF_ALLOWUNDO. |
| 15 RESULT | Asistido → técnico | data vacío al completar una acción o GET. En caso de error, motivo UTF-8 hasta 1020 bytes. |
| 16 CONFLICT | Asistido → técnico | id del DIR/BEGIN de carga detenido y nombre en data. |
| 17 CHOICE | Técnico → asistido | Mismo id de objeto. offset 1 reemplazar, 2 omitir o 3 mantener ambos. |
| 20 RELEASE | Técnico → asistido | id de orden. Libera las carpetas fijadas al acabar o cancelar la orden. |

**Listado.** data ocupa de 1 a 32768 bytes. El primer byte vale 0 si continúa, 1 al terminar y 3 al terminar recortado. Cada registro lleva un byte de tipo (0 archivo, 1 carpeta, 2 fija, 3 extraíble, 4 red, 5 acceso especial), tamaño en bytes y modificación UTC (dos uint64, el segundo en unidades FILETIME de 100 ns desde 1601), dos uint16 para las longitudes en bytes del nombre y la ruta, y ambos textos UTF-8 sin terminador. Todos los enteros del registro van en orden de red. Solo las filas de Inicio llevan ruta. Hasta 20 000 filas. Se valida antes de mostrar, comprobando longitudes, id, índice, tipo de listado y fin. Se espera NEXT antes de emitir otra página.

**Copia.** Cada DIR o BEGIN gestionado lleva job igual al id de la orden. El técnico agrega path de destino solo en el objeto inicial de una carga. Los hijos siempre usan parent. En GET se responde con el flujo de 051 en sentido inverso, sin transmitir el destino local. El técnico solo acepta la raíz pedida y conserva el destino elegido al encolar. Se mantienen la paridad, las cuotas y SHA-256 de 051. La confirmación DONE del último objeto completa la carga y RESULT completa la descarga. El envío manual anterior no lleva job ni path.

Los conflictos de descarga se deciden directamente en el técnico. Omitir responde DONE con job y offset 2 y salta el subárbol. Mantener ambos inserta « (1)», « (2)» y sucesivos antes de la extensión. Reemplazar carpetas combina su contenido sin borrar elementos ajenos. Los archivos se publican desde un temporal verificado. La elección para todos queda en la cola local. El asistido no abre el gestor, el Explorador ni diálogos de progreso para estas órdenes.

## Chat y ajustes remotos (055 B)

Se conserva la cabecera de versión 1. Windows anuncia en HELLO campo 4 la combinación de `KR_CAP_MULTI_SESSION = 1` y `KR_CAP_PRECHAT = 2`. Las funciones de sesión agregan `KR_FEATURE_SETTINGS = 128`. Una conversación previa no concede permisos, no consume una plaza de sesión y no interviene en SESSION_REQUEST, SESSION_ACCEPT ni CLOSE. CHAT (13) conserva el formato de 051.

### SETTINGS (18)

El relay y la app exigen sesión activa, pertenencia, función común 128 y permisos VIEW y CONTROL. El relay admite 10 tramas por segundo, emisor y sesión, con tope total de 40 para conexiones múltiples y 10 para simples. Las tramas de sesiones ajenas también consumen el límite global. Una carga mayor de 1024 bytes o un mensaje inválido corta la conexión del emisor.

`Settings` lleva en el campo 1 el identificador de sesión de 16 bytes, distinto de cero, en 2 la operación uint32, en 3 hasta 34 bytes de pares consecutivos (clave, índice de valor), en 4 el nombre UTF-8 de hasta 64 caracteres y en 5 un detalle UTF-8 de hasta 256 bytes. Nombre y detalle excluyen los controles C0, DEL y C1. Se omiten los campos vacíos. Se rechazan claves duplicadas o desconocidas, pares truncados y valores fuera de rango.

| op | Sentido | Campos adicionales |
|---|---|---|
| 1 GET | Técnico → asistido | Ninguno |
| 2 APPLY | Técnico → asistido | Uno o más pares editables y el nombre si cambia |
| 3 CHECK | Técnico → asistido | Ninguno. Consulta de versión, sin instalación |
| 4 VALUES | Asistido → técnico | Pares conocidos, nombre y versión en detalle |
| 5 RESULT | Asistido → técnico | Cada clave solicitada con su valor efectivo y el resultado común del lote en detalle |
| 6 CHECKED | Asistido → técnico | Resultado de la consulta en detalle |
| 7 ACCESS | Técnico → asistido | Contraseña de acceso nueva en el detalle (1 a 128 bytes UTF-8, sin controles) o detalle vacío para quitarla. Sin pares ni nombre. El asistido calcula la prueba y la envía al panel como en 054, y responde RESULT con la clave 8 |

Los índices siguen el orden de `preferences.inc` desde cero. Las opciones binarias usan 0 para No y 1 para Sí. La clave 17 siempre lleva índice 0 y permite borrar el nombre personalizado dejando el campo 4 vacío.

| Clave | Preferencia | Índices | Edición desde el visor |
|---|---|---|---|
| 1 | Abrir en Ajustes | 0–1 | Sí |
| 2 | Instalado | 0–1 | No (solo se informa) |
| 3 | Inicio con Windows | 0–1 | Sí |
| 4, 5, 6 | Acento, tamaño del ID, fondo simple | 0–2, 0–2, 0–1 | Sí |
| 7, 9, 10 | Aceptar solicitudes, permiso sugerido, seguir en bandeja | 0–1 | Sí |
| 8 | Acceso configurado | 0–1 | Con ACCESS (op 7), nunca en APPLY |
| 11, 12, 13 | Ocultar ID, impedir copia, permitir modo privacidad | 0–1 | Sí |
| 14, 15 | Calidad, cuadros por segundo | 0–2, 0–4 | Sí |
| 16 | Solo actualizar a mano | 0–1 | Sí |
| 17 | Nombre personalizado | 0 | Sí |

El asistido rechaza el lote si tiene cambios locales sin guardar. La respuesta contiene los valores que quedaron tras aplicar o revertir el lote. La clave 8 informa únicamente si existe acceso configurado. **Decisión del propietario (055):** los ajustes sensibles (inicio con Windows, Seguridad, Privacidad, política de actualización y contraseña de acceso) se aplican desde la sesión sin aviso en el equipo asistido, siempre con CONTROL concedido en esa sesión; los cambios quedan visibles en los Ajustes del propio equipo. La contraseña solo viaja en ACCESS (TLS hasta el relay, como el resto de la sesión), nunca se registra. El relay guarda en `Sesion.ajustes_remotos` la hora y los nombres de los ajustes pedidos (APPLY y ACCESS), sin valores, y el panel los muestra en Sesiones. Nunca se transmiten pruebas de acceso ni datos de Cuenta.

### PRECHAT (19)

`Prechat` admite hasta 8192 bytes. Campo 1, identificador aleatorio de 16 bytes no todos cero que elige quien inicia. Campo 2, operación uint32. Campo 3, ID de nueve cifras del destinatario que el relay reemplaza al entregar por el ID autenticado del emisor. Campo 4, texto plano UTF-8 sin NUL de 1 a 2000 puntos de código y hasta 8000 bytes, solo para las operaciones 1 y 2. Campo 5, nombre verificado por el relay, hasta 128 bytes UTF-8 imprimibles. El cliente omite el nombre al enviar.

| op | Significado |
|---|---|
| 1 OPEN | Primer mensaje. Crea una conversación para el par de conexiones |
| 2 MESSAGE | Mensaje o respuesta en esa conversación y con el mismo interlocutor |
| 3 READ | El destinatario indica lectura al iniciador. Leer no detiene el recordatorio |
| 4 CLOSE_CHAT | Fin por cierre, vencimiento o desconexión |
| 5 UNAVAILABLE | Solo relay. Mismo estado para ID desconocido, desconectado, sin capacidad o conversación no válida |
| 6 THROTTLED | Solo relay. Se alcanzó un límite de aperturas o mensajes |

El relay mantiene en memoria participantes, marcas de tiempo y vencimiento de 24 h desde la apertura. Admite una conversación por par dirigido y hasta 32 por conexión. Cuenta intentos de apertura por ID verificado aun tras reconectar, hasta 5 por minuto y 30 por hora. Admite 30 mensajes por minuto por conversación entre ambos sentidos, incluida la apertura. El máximo global de PRECHAT es 120 tramas por minuto por conexión. No guarda texto en la base. TLS termina en el relay. Los extremos anteriores que no anuncien la capacidad o la función correspondiente no reciben tramas nuevas.

## Conexión con el panel web (HTTP)

El alta y la señal de presencia no usan estas tramas: van por HTTPS al panel, con el contrato de [../docs/PANEL.md](../docs/PANEL.md). El motor arma la petición (`kr_panel_build_request`) y valida la respuesta (`kr_panel_parse_response`):
- **Petición:** HTTP/1.0 con `Connection: close`, `Authorization: Bearer` y cuerpo JSON. Nunca se usa transferencia fragmentada.
- **Respuesta:** hasta 64 KiB. Se rechazan `Transfer-Encoding` y un `Content-Length` repetido o inválido. Si es 2xx, exige un JSON con `codigo` entre 100000000 y 999999999. El intervalo se acota a [10, 3600] s.
- **Transporte:** solo TLS 1.3, con la cadena validada contra las raíces que trae la app. Si falla, no se envía nada.

## Inventario 024

El generador kr_panel_build_inventory_request añade los textos opcionales procesador (128) y memoria (32, RAM en MiB). Se mantiene el generador anterior. El inventario no determina el ID.

### Nombre en el chat y marca de verificado (055)

Pedido del propietario: quien recibe el chat ve solo el nombre de quien le escribe, sin el ID, con una marca de verificado. El nombre se elige en Ajustes → Privacidad → «Nombre en el chat» (vacío = nombre del equipo).

- `Prechat.name` (5) ahora lo puede mandar el emisor (hasta 128 bytes UTF-8 imprimibles). El relay lo normaliza (sin controles ni espacios de más) y, si viene vacío, pone el nombre del equipo. `Prechat.verified` (6, 0 o 1) **solo lo pone el relay**: un cliente que lo envíe es rechazado.
- `SessionRequest.chat_name` (7, hasta 128 bytes) lo manda el técnico; el relay lo normaliza y agrega `verified` (8). Ambos campos solo llegan a receptores que anuncian `KR_CAP_PRECHAT` (Windows 0.8.2 o posterior); Windows 0.8.1 o anterior y Android no los reciben.
- **Verificado** significa que la app del emisor tiene iniciada la sesión de un usuario activo del panel (`Equipo.sesion_cuenta` activo): personal propio de la empresa. El relay lo consulta en la base y lo guarda 60 s por conexión. El nombre lo elige cada equipo; la marca no certifica el nombre sino que quien escribe es personal con usuario del panel.
- La app del asistido muestra el nombre y la marca. Sin marca, la cabecera dice «SIN VERIFICAR · ID 111 222 333», para que nadie pueda hacerse pasar por soporte con un nombre falso.

## 057 · Copiar y pegar archivos en Windows

Se negocia `FEATURE_CLIPFILES = 256` en SESSION_REQUEST y SESSION_ACCEPT. FILE (14) admite estas operaciones únicamente con sesión activa, VIEW, permiso FILES (8) y funciones comunes FILES (2), FILEMANAGER (64) y CLIPFILES (256). El relay y el receptor verifican el sentido. La inyección del clic y las teclas exige además CONTROL. El texto de 037 conserva su permiso y trama propios.

Rige el sobre de 055. `session_id` tiene 16 bytes e `id` es un uint32 no nulo. Las respuestas repiten el identificador de la orden. `parent`, `job` y `offset` valen cero salvo la indicación para 24. Los campos sin uso van vacíos. Windows asigna al copiador identificadores a partir de 0x80000001, separados de los del gestor. La paridad de 051 sigue correspondiendo a los objetos de la transferencia.

| Operación | Sentido | Campos y respuesta |
|---|---|---|
| 21 CLIPDIR | Técnico → asistido | Sin `path` ni `data`. Crea una carpeta temporal nueva de esta sesión. Devuelve CLIPPATH o RESULT con error. |
| 22 CLIPPATH | Asistido → técnico | `path` es la ruta absoluta de la carpeta creada. Sin `data`. Solo se acepta para la orden pendiente. |
| 23 CLIPSET | Técnico → asistido | `path` repite la última carpeta emitida, aún sin consumir. `data` enumera los nombres de las raíces. El asistido comprueba que existan como hijos directos, fija sus rutas, publica CF_HDROP con efecto copiar y devuelve RESULT vacío o el motivo del error. |
| 24 CLIPOFFER | Asistido → técnico | Sin `path`. `data` enumera las rutas absolutas copiadas durante la sesión. `offset` vale 0 para la lista completa o 1 si solo entró un prefijo. El técnico avisa del recorte y pide cada raíz por GET. |

Las listas contienen de 1 a 1020 bytes UTF-8 en total. Un único byte NUL separa entradas. Se rechazan entradas vacías y NUL inicial o final. Rigen las reglas de 055 para cada componente y ruta, sin raíces de unidad solas. `path` admite hasta 1036 bytes y 259 unidades UTF-16. El relay valida la sintaxis. La app comprueba existencia y rechaza puntos de reanálisis al acceder al disco. Si los nombres no caben en CLIPSET, el técnico detiene la carga antes de pedir CLIPDIR.

Cada raíz usa una orden BEGIN/DIR o GET de 055, con `job`, `path`, acuses, SHA-256 y RELEASE sin cambios. El copiador y el gestor se turnan en el mismo Endpoint. Comparten los topes de 051 de 4096 elementos y 4 GiB por sesión y sentido, 2 GiB por archivo y profundidad 32. CLIPDIR y CLIPSET esperan hasta 30 segundos. Cancelar descarta el parcial activo y omite el gesto de pegado. Tras RESULT satisfactorio el técnico envía INPUT para el clic normalizado si hubo arrastre y luego Ctrl+V. RESULT confirma la preparación del portapapeles. El Explorador decide el destino y termina la copia de forma independiente. Cada extremo conserva las carpetas hasta cerrar la sesión.
