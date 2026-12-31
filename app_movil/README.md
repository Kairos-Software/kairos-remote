# app_movil/ · App Android (Kotlin)

Versión 0.5.1 (versionCode 9, entrada 054: inicio con el teléfono, contraseña en el panel, actualización e historial), para Android 7 (API 24) o posterior. Registra el dispositivo en el panel, muestra su ID y, **desde Android 10, ve y controla otros equipos y comparte su propia pantalla** a través del relay.

## Qué hace

- **Al cerrar la pantalla principal** con Atrás o desde Recientes, la app sigue conectada al relay en Android 10+ y mantiene las señales al panel. «Disponible con la app cerrada» se activa por omisión si la preferencia nunca se guardó. Se conserva un «no» explícito. «Iniciar con el teléfono» sigue siendo opcional.
- **Abrir y Salir** están en el aviso de espera. Salir también está en Ajustes → Acerca de. Termina la sesión, desconecta, cancela la tarea de actualización y cierra las tareas de la app sin cambiar las preferencias. Volver a abrir la app reactiva la espera si corresponde. La notificación de captura conserva «Finalizar».
- **Avisos y energía.** La app pide permiso de notificaciones en Android 13+. Sin permiso Android puede ocultar los avisos, incluidas las solicitudes y las acciones de espera. Revisá Ajustes → Permisos del teléfono. El servicio usa `specialUse` durante la espera en Android 14+ y `mediaProjection` al compartir. Forzar la detención desde el sistema o las restricciones de batería del fabricante pueden interrumpir la disponibilidad.

- **Alta y señal** en el panel, con el inventario que Android permite (entrada 032): marca y modelo, chip, memoria, almacenamiento interno y tarjetas SD. Android no deja leer los usuarios del teléfono ni la marca del almacenamiento.
- **Dar asistencia (técnico):**
  - Se escribe el ID del otro equipo y, si se conoce, su contraseña de acceso, y se pulsa «Conectar».
  - Sin contraseña, el otro equipo pregunta. Con la contraseña correcta, entra sin esperar (motor/PROTOCOLO.md).
- **Visor:** pantalla completa en horizontal. Decodifica el VP8 con MediaCodec. La barra muestra resolución, Mbps y FPS de los cuadros presentados. El cursor remoto se mueve sobre la imagen sin esperar al video y respeta el zoom.
  - **Solo ver:** dos dedos acercan, un dedo desplaza y el doble toque vuelve al tamaño completo.
  - **Con control:**
    - un toque es un clic y mantener apretado es clic derecho;
    - arrastrar con un dedo arrastra con el botón izquierdo;
    - dos dedos acercan; con zoom, desplazan, y sin zoom, hacen de rueda.
  - **Barra:** Teclado (el del teléfono, más Esc, Tab, Win, Supr, Inicio, Fin, flechas y F5), Pegar (manda el portapapeles del teléfono y pulsa Ctrl+V), Ocultar y Finalizar.
  - Lo que se copia en el otro equipo llega al portapapeles del teléfono, y lo que se copia en el teléfono con el visor a la vista pasa solo al otro equipo (entrada 039).
- **Recibir asistencia (entrada 038):**
  - Llega la solicitud y se abre «Solicitud de asistencia» (o una notificación, si Android no deja abrir pantallas desde segundo plano), con Aceptar, Solo ver y Rechazar. Vence a los 58 s.
  - Con la contraseña de acceso correcta no se pregunta, pero **Android igual muestra su ventana para confirmar la captura de pantalla en cada sesión**: ninguna app puede saltearla.
  - **Flujo negociado** con Windows o Android 0.5.0+. El visor confirma la secuencia al actualizarse su textura. El asistido limita la ventana a 2–8 cuadros, ajusta la tasa de MediaCodec y pide una clave de recuperación tras 4 segundos sin progreso. Una pantalla táctil informa cursor oculto. Con versiones anteriores conserva la clave periódica de 3 segundos.
  - La pantalla sale en VP8 por MediaCodec (`Pantalla.kt`), escalada según la calidad elegida. Al girar el teléfono se reinicia con un cuadro clave del nuevo tamaño.
  - **Control:** con el servicio de accesibilidad activado (`Accesibilidad.kt`), el clic es un toque, mantener es toque largo, arrastrar desliza, el clic derecho es Atrás, la rueda desplaza y el teclado escribe en el campo con foco. Esc, Win y Aplicaciones (o los botones del visor de Windows) son Atrás, Inicio y Recientes. Ctrl+A, C, X y V seleccionan, copian, cortan y pegan.
  - Durante la sesión hay una notificación fija con «Finalizar».
- **Ajustes (`Ajustes.kt`):**
  - **Cuenta → Mis equipos.** Iniciar sesión no agrega el teléfono. Se puede agregar o quitar este equipo, buscar por nombre, alias o ID, agregar otro por su ID y tocar para conectar. La lista muestra hasta 500 equipos de la cuenta con presencia y batería, y se actualiza cada 15 segundos. Si hay una clave guardada, se pide al panel al conectar, sujeta a permiso y auditoría. No se guarda en la app.
  - Recibir asistencia: aceptar solicitudes, permitir control, compartir portapapeles, disponible con la app cerrada e iniciar con el teléfono.
  - Permisos del teléfono: accesibilidad, notificaciones y batería sin restricciones.
  - **Seguridad → Acceso sin confirmación.** La contraseña requiere al menos 8 caracteres, hasta 128 bytes UTF-8 y ningún carácter de control. Se bloquea el acceso por 10 minutos tras 5 fallos. La contraseña queda cifrada con AES-GCM y una clave de Android Keystore.
  - Al guardar o quitar la contraseña, la app envía el cambio por HTTPS a `POST /api/v1/equipo/clave-acceso` con el token del dispositivo. El único campo es `clave` y el valor vacío la borra. El panel la cifra y permite verla al personal autorizado. Una contraseña de una versión anterior se sincroniza cuando se vuelve a guardar.
  - Si el envío falla, se reintenta después de cada alta o señal correcta hasta recibir 200 o 403 (equipo dado de baja). Una marca en las preferencias identifica el cambio pendiente. Se reutiliza la copia cifrada local y se descarta una respuesta anterior si la contraseña ya cambió.
  - Rendimiento: calidad y cuadros por segundo de la pantalla compartida.
  - **Acerca de → Buscar actualizaciones.** La búsqueda manual y la tarea con red de JobScheduler (cada 6 horas) usan el mismo instalador. Si hay una sesión o una solicitud de asistencia, se reintenta en 10 minutos. Android puede aplazar ambos trabajos. Si empezó una sesión durante la descarga, aunque ya haya terminado, también se espera.
  - La app verifica versión, tamaño (hasta 64 MiB), SHA-256, nombre del paquete y versionCode. Vuelve a comprobar los bytes al copiarlos de la caché privada a PackageInstaller. Android comprueba la firma. El complemento se actualiza por separado.
  - Desde Android 12 se solicita instalar sin intervención. Android decide si lo permite. Si requiere confirmación, se muestra «Actualización de Kairos Remote lista» y al tocarla se vuelve a comprobar que no haya sesión. En una búsqueda manual con Ajustes visible, la confirmación puede abrirse directamente. En Android 7 a 11 se necesita confirmación. Android 8+ puede pedir que se permita instalar desde esta fuente. Si se bloquearon las notificaciones, usá la búsqueda manual.
  - Tras reemplazar la app, se vuelve a iniciar la espera si «Disponible con la app cerrada» está activado y el teléfono admite sesiones. No hace falta activar «Iniciar con el teléfono».
  - **Acerca de → Historial de versiones.** Muestra las cuatro versiones más recientes, la instalada, la fecha y hora de publicación en Argentina y un resumen. «Ver todo» despliega las anteriores.
  - Privacidad permite ocultar el ID, también en la notificación y en la fila del teléfono.

## Dos APK y firma de producción (entrada 040)

Play Protect bloqueó la instalación («Aplicación bloqueada para proteger tu dispositivo… robo de identidad o fraude financiero»). Lo hace con las apps que vienen de fuera de Play y piden **accesibilidad**, si su desarrollador no está verificado ante Google. Por eso hay dos APK:

| APK | Paquete | Qué hace |
|---|---|---|
| `KairosRemote-android.apk` | `ar.com.grupokairos.remote` | Toda la app **sin** accesibilidad: alta, ver y controlar otros equipos, compartir la pantalla del teléfono, cuenta y Ajustes |
| `KairosRemote-control-android.apk` | `ar.com.grupokairos.remote.control` | Complemento opcional con el servicio de accesibilidad, para que el técnico toque y escriba en el teléfono. Su pantalla explica cómo activarlo |

- **Comunicación:**
  - La app se conecta al `ServicioControl` del complemento solo durante una sesión con permiso de control, y le manda cada acción en texto (`CodigoAccion`, en `Gestos.kt`).
  - El servicio exige el permiso `ar.com.grupokairos.remote.permission.CONTROL`, de nivel **firma**: solo lo puede usar una app firmada con la misma clave.
  - El complemento vuelve a validar cada acción y devuelve el texto copiado con Ctrl+C o Ctrl+X.
- **Firma:**
  - Los dos APK se firman con la clave de producción «CN=Grupo Kairos», que `compilar.ps1` creó la primera vez en `%LOCALAPPDATA%\KairosRemote\firma\kairos-android.p12` (RSA 3072, alias `kairos`).
  - Su contraseña es aleatoria y está cifrada con DPAPI en `clave.dpapi`.
  - **Hay que respaldar esa carpeta y la contraseña** (`mostrar-clave-firma.ps1` la muestra una vez): sin ellas no se pueden publicar actualizaciones que se instalen encima.
  - Las versiones anteriores estaban firmadas con la clave de prueba: hay que **desinstalarlas una vez** antes de instalar la 0.4.1.
- **Play Protect** puede seguir advirtiendo con el complemento hasta que Grupo Kairos se verifique como desarrollador ante Google (o lo publique en Play). Mientras tanto, para instalarlo hay que apagar «Analizar apps con Play Protect» un momento, o instalarlo por cable con `adb install`.

## Límites conocidos

- **TLS 1.3:** el relay solo acepta TLS 1.3, que Android trae desde la versión 10. En Android 7 a 9 la app se registra, pero no puede abrir sesiones. Para eso hay que sumar Conscrypt (biblioteca de Google), que es el paso pendiente.
- **Android como equipo asistido:**
  - MediaProjection se confirma en cada sesión; por eso, en un teléfono el acceso con contraseña no es totalmente sin confirmación.
  - Con el teléfono bloqueado no se puede confirmar: la solicitud vence.
  - Las ventanas marcadas como seguras (bancos, contraseñas) se ven en negro.
- **Accesibilidad en Android 13+:** en el complemento, instalado fuera de Play, primero hay que permitir la «configuración restringida» desde la información de la app (lo explica su pantalla).
- **Portapapeles del teléfono asistido hacia el técnico:** Android no deja leer el portapapeles desde segundo plano. Lo que se copia con Ctrl+C o Ctrl+X desde el técnico se le manda directo; lo copiado a mano en el teléfono no.
- **Sin probar en un teléfono:** las pruebas de esta carpeta corren el protocolo, el cliente del relay, la traducción de gestos y el acceso en la JVM de la PC. La interfaz, MediaProjection, MediaCodec y la accesibilidad se prueban en un teléfono.

## Archivos

| Archivo | Qué es |
|---|---|
| `Registro.kt` | Alta, inventario y presencia compartidos por la pantalla y el servicio |
| `Flujo.kt` | Ventana, retardo, bytes confirmados y tasa de video en Kotlin puro |
| `MisEquipos.kt`, `Equipos.kt` | Pantalla de la cuenta y validación de las filas de la API v2 |
| `Actualizaciones.kt`, `Paquete.kt` | Consulta, descarga, verificación, tareas, instalación con PackageInstaller y confirmación |
| `Historial.kt` | Publicaciones de Android en orden descendente, con fecha, hora y resumen |
| `Main.kt` | Pantalla principal: ID, estado de Recibir asistencia, Dar asistencia (ID, contraseña, Conectar o Cancelar) y acceso a Ajustes |
| `Ajustes.kt` | Pantalla de Ajustes (entrada 038) |
| `Preferencias.kt` | Ajustes guardados y sincronización de la contraseña de acceso cifrada (AndroidKeyStore) |
| `Acceso.kt` | Contraseña válida, comparación en tiempo constante y bloqueo por intentos. Sin Android |
| `Compartir.kt` | Solicitud de asistencia y ventana de captura de Android |
| `ServicioRemoto.kt` | Servicio en primer plano (espera en segundo plano y captura), notificaciones, arranque con el teléfono y reanudación tras actualizar |
| `Pantalla.kt` | MediaProjection y codificador VP8 (MediaCodec) |
| `Complemento.kt` | Conexión con el complemento de control (entrada 040) |
| `control/` | APK del complemento: `Accesibilidad.kt` (toques, botones del sistema y edición de texto), `Control.kt` (`ServicioControl` y la pantalla `Inicio`), su manifiesto y `res/` |
| `mostrar-clave-firma.ps1` | Muestra la contraseña de la clave de firma, para respaldarla |
| `Panel.kt` | POST autenticado del panel para registro, cuenta, equipos y actualizaciones |
| `Gestos.kt` | Traducción de INPUT a acciones de Android, edición de texto y escala de la pantalla. Sin Android |
| `Sesiones.kt` | Cliente único del relay para toda la app (TLS 1.3 con el nombre del servidor verificado), portapapeles y avisos |
| `Relay.kt` | Conexión con el relay: HELLO, WELCOME, PING, pedido, aceptación, video, control, portapapeles y reconexión. Sin dependencias de Android |
| `Protocolo.kt` | Tramas y mensajes del protocolo Kairos, más la prueba de la contraseña (PBKDF2). Sin dependencias de Android |
| `Visor.kt` | Visor a pantalla completa, gestos, teclado y decodificador VP8 (MediaCodec) |
| `AndroidManifest.xml` | Permisos, versión mínima, actividades |
| `compilar.ps1` | Compila y firma el APK con el SDK de `D:\Android\Sdk`. Toma el logo de `diseno_kairos_remote/marca/` |
| `pruebas/` | `PruebasProtocolo.kt` (bytes idénticos a relay/protocolo.py, más entradas inválidas), `ClientePrueba.kt` (cliente manejado por relay/tests/test_cliente_android.py) y `probar.ps1`, que los compila y corre. Lo llama `scripts\probar-todo.ps1` |

Para pruebas locales, `pruebas\probar.ps1` crea un JAR temporal por ejecución. La opción `-KeepDb` conserva la base de prueba. Las pruebas JVM comprueban también el pedido de contraseña y sus reintentos, la decisión de instalar según la sesión y el orden del historial contra `VERSION_APP` de `Main.kt`. Las pruebas JVM de equipos validan los campos ya deserializados. El lector JSON de Android y la interfaz requieren un teléfono.

Al compilar la app principal, `compilar.ps1` escribe también `KairosRemote-android.sha256` y `KairosRemote-android.version` (desde el manifiesto). Publicar ambos junto al APK para que la API pueda ofrecerlo.

Los APK se generan fuera del repositorio, en `%LOCALAPPDATA%\KairosRemote\panel\paquetes`, y apuntan siempre a producción (`kairosremote.grupokairosarg.com`).
