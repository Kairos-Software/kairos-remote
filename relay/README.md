# relay/ · Sesiones remotas: encuentro, retransmisión e historial

App de Django que hace de **intermediario** entre los dos equipos de una sesión, como el servidor de TeamViewer, AnyDesk o RustDesk. Es código propio (decisión 013), en Python, sin bibliotecas nuevas: usa `asyncio` y `ssl`, que vienen con Python, y la misma base PostgreSQL del panel. Decisión del propietario: entrada 031.

```
 Técnico ──TLS 1.3──┐                ┌──TLS 1.3── Equipo asistido
                    ▼                ▼
              manage.py relay (puerto 8443)
                    │
              PostgreSQL: Equipo (quién es quién) y Sesion (historial)
```

## Cómo funciona

1. **Conexión permanente:** al abrirse, cada app se conecta y se presenta con `HELLO` y su token. Si el equipo existe en el panel y no está de baja, recibe `WELCOME` con su ID y queda «conectado». Manda `PING` cada 20 s; si se calla 60 s, se la desconecta.
2. **Pedido por ID:** el técnico envía `SESSION_REQUEST` con el ID del otro equipo.
   - El relay **reemplaza el nombre que mandó el técnico** por su ID verificado y el nombre de su equipo, así el receptor no puede ser engañado.
   - Si el ID no está conectado o no existe, responde «no conectado», sin distinguir un caso del otro, para no revelar qué IDs existen.
3. **El equipo asistido decide:** ve el aviso y responde `SESSION_ACCEPT` (con los permisos que concede) o `SESSION_REJECT`. Si no responde en 60 s, la solicitud vence. **Conocer un ID no da acceso.**
4. **Video:** solo con la sesión aceptada y el permiso de ver, el relay reenvía los `VIDEO` del asistido al técnico, sin recodificar. El técnico no puede mandar video, y nadie puede aceptar, cerrar ni mandar video en una sesión ajena.
5. **Fin:** `CLOSE` desde cualquiera de los dos lados, o un corte de red. El otro extremo recibe el aviso.
6. **Control y portapapeles (entrada 037):**
   - Con el permiso de control concedido, el relay reenvía los `INPUT` (mouse y teclado) del técnico al equipo asistido.
   - Con el de portapapeles, reenvía los `CLIPBOARD` en los dos sentidos.
   - Sin el permiso, o antes de aceptar, los descarta. El equipo asistido no puede mandar `INPUT`.
7. **Acceso con contraseña (entrada 037):**
   - El relay reenvía al equipo asistido la prueba de la contraseña (`access_proof`) sin mirarla ni registrarla.
   - El equipo asistido la compara y acepta solo, o responde «contraseña incorrecta» (motivo 6), que el relay pasa al técnico.

8. **Herramientas de Windows 0.6.0 (051)**. El relay negocia las funciones 2 (archivos) y 4 (chat) igual que la 1 (flujo). Reenvía CHAT y FILE en ambas direcciones solo en la sesión activa y con la función común. Para FILE también exige el permiso 8. Los archivos y el chat no se guardan en el historial. Véase [el protocolo](../motor/PROTOCOLO.md).

9. **Escritorio de Windows 0.7.0 (052)**. MONITORS (15, función 8) permite listar y elegir pantallas incluso con «Solo ver». El relay conserva la revisión y el número de monitores de cada sesión para rechazar selecciones obsoletas. PRIVACY (16, función 16) y SYSTEM (17, función 32) requieren control concedido. Solo el técnico envía solicitudes y solo el asistido devuelve estados. La negociación con ambos extremos evita enviar tipos desconocidos a Windows anteriores o Android.

10. **Sesiones simultáneas (053)**. HELLO admite `capabilities` en el campo 4. Con el bit `KR_CAP_MULTI_SESSION` la conexión admite hasta 16 sesiones en total, incluidas las solicitudes pendientes, como técnico o asistido. Sin el bit sigue admitiendo una. Un segundo pedido del mismo técnico al mismo receptor o un extremo lleno produce OCUPADO y se registra como ocupado. Tras aceptar, el relay puede informar al técnico multi el alias o nombre de la ficha en SESSION_ACCEPT. Los permisos y las funciones se negocian por sesión.

11. **Gestor de archivos (055)**. FILE mantiene el límite de 32832 bytes. En sesión activa con VIEW, permiso 8 y funciones 2 y 64, se admiten LIST, NEXT, GET, MKDIR, RENAME, TRASH, CHOICE y RELEASE desde el técnico. PAGE, RESULT y CONFLICT vuelven desde el asistido. DIR y BEGIN gestionados llevan una orden y solo el técnico puede indicar destino. Los bloques, acuses y envíos manuales de 051 mantienen su contrato. Se comprueban dirección y tamaño antes de encolar. Las rutas y listados no se persisten. El detalle de las operaciones está en [el protocolo](../motor/PROTOCOLO.md).

El cierre individual libera solo el par correspondiente. Al perder o reemplazar la conexión se termina cada sesión y se notifica al otro participante. El descarte de video, la espera del próximo cuadro clave y la cola de archivos son independientes por sesión. Los límites de eventos se cuentan por sesión y emisor, con un techo global por conexión de cuatro veces cada límite para equipos multi. Las conexiones simples mantienen sus límites anteriores.

La tabla `Sesion` conserva el técnico, el equipo asistido (o el ID pedido), permisos pedidos y concedidos, estado, horarios, quién terminó, las IP y la nota opcional del técnico. La migración `0005_sesion_nota` agrega el campo. El panel muestra el texto escapado en un desplegable de Sesiones.

## Límites contra abusos

| Qué | Límite |
|---|---|
| Presentación | 10 s para enviar `HELLO`; cualquier otra cosa corta la conexión |
| Fallos de presentación por IP | 20 por minuto; después esa IP no se atiende durante un minuto |
| Solicitudes por equipo | 10 por minuto |
| Tramas de control | 4 KiB; portapapeles hasta 256 KiB de texto; video hasta 4 MiB |
| Chat y archivos | CHAT hasta 8064 bytes. FILE hasta 32832 bytes. Si el bloque excedería la cola de 768 KiB se espera el vaciado del transporte |
| Escritorio de Windows | MONITORS, PRIVACY y SYSTEM de hasta 192 bytes cada una, 30 por segundo en conjunto por sesión y emisor |
| Mouse y teclado | 400 tramas `INPUT` por segundo por sesión y emisor |
| Flujo | 240 VIDEO_ACK y 240 CURSOR por segundo por sesión y emisor |
| Técnico lento | Con más de 768 KiB pendientes se descartan cuadros hasta el próximo cuadro clave; con 16 MiB se corta |
| Conexiones simultáneas | 5000 |

## Archivos

| Archivo | Qué hace |
|---|---|
| `servidor.py` | El servicio: conexiones, máquina de estados de cada sesión y límites |
| `protocolo.py` | Tramas `KR` y mensajes de `motor/proto/kairos.proto`, con las mismas validaciones que el motor C++ |
| `basedatos.py` | Consultas al ORM: autenticar el token, buscar un ID, crear, aceptar y terminar sesiones |
| `models.py` | Modelo `Sesion` (historial) |
| `management/commands/relay.py` | `manage.py relay` |
| `vistas.py`, `templates/relay/` | Pantalla **Sesiones** del panel (`/sesiones/`, permiso «Ver el historial de sesiones») |
| `migrations/` | 0001 crea `Sesion`; 0002 da el permiso de ver sesiones a los roles iniciales |
| `tests/` | Protocolo, servidor de punta a punta con clientes simulados por la red, pantalla y comando. `test_control.py`: control, portapapeles y contraseña. `test_cliente_android.py`: el cliente Kotlin de la app Android contra el relay real (lo corre `app_movil/pruebas/probar.ps1`) |

## Gestor de IDs y configuración (entrada 032)

- Al recibir WELCOME, el relay anota en el equipo `relay_conectado` (desde cuándo) y `relay_ip`; al desconectarse los borra. Al arrancar borra todos, porque no hay ninguna conexión viva.
- Cada 30 s escribe su señal de vida en `ServerConfig` (`relay_inicio`, `relay_senal`) y relee la configuración que se edita en el **Gestor de IDs** del panel: aceptar sesiones nuevas (apagado, las solicitudes reciben «bloqueado»), tiempo para aceptar (10 a 300 s) y solicitudes por minuto de cada equipo (1 a 60). Rige para las solicitudes nuevas.
- El panel muestra el relay «En funcionamiento» si su última señal tiene menos de 90 s.

## Ejecutar

```powershell
# Desarrollo: sin cifrar, solo en 127.0.0.1 (la app usa tcp://127.0.0.1:8443 si el panel es http://127.0.0.1)
.\entorno\Scripts\python.exe manage.py relay

# Con TLS 1.3 (producción, o una prueba local con certificado de prueba)
.\entorno\Scripts\python.exe manage.py relay --certificado fullchain.pem --clave privkey.pem
```

| Opción | Variable de entorno | Predeterminado |
|---|---|---|
| `--escuchar` | `KAIROS_RELAY_ESCUCHAR` | `127.0.0.1`; `0.0.0.0` en producción |
| `--puerto` | `KAIROS_RELAY_PUERTO` | `8443` |
| `--certificado`, `--clave` | `KAIROS_RELAY_CERTIFICADO`, `KAIROS_RELAY_CLAVE` | Sin certificado solo arranca en 127.0.0.1 y fuera de producción |
| `--espera-respuesta` | — | 60 s para aceptar |

**Prueba local con TLS** (certificado de prueba fuera del repositorio, nunca en producción):

```bash
# Git Bash, en una carpeta temporal
MSYS_NO_PATHCONV=1 openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout ca.key -out ca.pem -days 30 -subj "/CN=Kairos Prueba Relay CA" -addext "basicConstraints=critical,CA:TRUE" -addext "keyUsage=critical,keyCertSign,cRLSign"
MSYS_NO_PATHCONV=1 openssl req -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -keyout relay.key -out relay.csr -subj "/CN=localhost"
printf "basicConstraints=critical,CA:FALSE\nkeyUsage=critical,digitalSignature\nextendedKeyUsage=serverAuth\nsubjectAltName=DNS:localhost\n" > ext.cnf
MSYS_NO_PATHCONV=1 openssl x509 -req -in relay.csr -CA ca.pem -CAkey ca.key -CAcreateserial -out relay.pem -days 30 -extfile ext.cnf
```

Después: `manage.py relay --puerto 7444 --certificado relay.pem --clave relay.key` y la app con `--panel http://127.0.0.1:8770 --relay tls://localhost:7444 --ca-prueba ca.pem`.

## Pendiente

- **Cifrado de punta a punta:** hoy el TLS termina en el relay, así que el servidor podría ver la imagen. Se prevé X25519 con libsodium entre los dos equipos (DECISION-TECNOLOGIA.md).
- Conexión directa entre equipos cuando la red lo permita; hoy todo pasa por el relay.
- Medir CPU, memoria y tráfico con 5 y 10 sesiones en la VPS.

## 055 B · Conversaciones previas y ajustes

PRECHAT (19) usa el bit 2 de HELLO en ambos extremos. El relay asigna el ID y nombre verificados. Solo OPEN crea una conversación y las respuestas requieren las mismas dos conexiones y el mismo identificador. La desconexión o sustitución de una conexión y el vencimiento a las 24 h liberan el estado y notifican el cierre. El texto no se registra. Los límites por emisor son 5 aperturas por minuto y 30 por hora, incluso si se reconecta. Cada conversación admite 30 mensajes por minuto.

SETTINGS (18) requiere sesión activa, función común 128 y permisos VIEW y CONTROL. Se validan sentido, claves, índices y tamaños antes de reenviar. El relay reconstruye las tramas con los campos validados. Los límites y operaciones se detallan en [el protocolo de 055 B](../motor/PROTOCOLO.md). Las pruebas están en `tests/test_chat_settings.py`. ACCESS (op 7) lleva la contraseña de acceso nueva o vacía; APPLY y ACCESS se registran en `Sesion.ajustes_remotos` (hora y nombres de los ajustes, sin valores) y el panel los muestra en Sesiones.

**Nombre en el chat (055).** PRECHAT y SESSION_REQUEST llevan el nombre que eligió el emisor para el chat; el relay lo normaliza y agrega la marca de verificado solo si la app del emisor tiene iniciada la sesión de un usuario activo del panel (`basedatos.verificado`, caché de 60 s por conexión). Solo se envían a conexiones con `KR_CAP_PRECHAT`.

## 057 · Archivos del portapapeles

FILE 21 a 24 requiere VIEW, FILES (8) y funciones comunes 2, 64 y 256. CLIPDIR y CLIPSET salen del técnico. CLIPPATH y CLIPOFFER salen del asistido. El relay valida las rutas y listas UTF-8 de hasta 1020 bytes, conserva el aviso de oferta parcial y reenvía por la cola de archivos de la sesión. Las copias usan las operaciones de 055. Sin el bit común 256 no se reenvían las cuatro operaciones nuevas. Ver [protocolo](../motor/PROTOCOLO.md) y las pruebas de negociación, sentido y límites en `tests/test_herramientas.py`.
