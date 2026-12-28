# app_movil/ · App Android (Kotlin)

Versión 0.2.0 (entrada 037), para Android 7 (API 24) o posterior. Registra el dispositivo en el panel, muestra su ID y, **desde Android 10, ve y controla otros equipos** a través del relay.

## Qué hace

- **Alta y señal** en el panel, con el inventario que Android permite (entrada 032): marca y modelo, chip, memoria, almacenamiento interno y tarjetas SD. Android no deja leer los usuarios del teléfono ni la marca del almacenamiento.
- **Dar asistencia (técnico):**
  - Se escribe el ID del otro equipo y, si se conoce, su contraseña de acceso, y se pulsa «Conectar».
  - Sin contraseña, el otro equipo pregunta. Con la contraseña correcta, entra sin esperar (motor/PROTOCOLO.md).
- **Visor:** pantalla completa en horizontal. Decodifica el VP8 con MediaCodec.
  - **Solo ver:** dos dedos acercan, un dedo desplaza y el doble toque vuelve al tamaño completo.
  - **Con control:**
    - un toque es un clic y mantener apretado es clic derecho;
    - arrastrar con un dedo arrastra con el botón izquierdo;
    - dos dedos acercan; con zoom, desplazan, y sin zoom, hacen de rueda.
  - **Barra:** Teclado (el del teléfono, más Esc, Tab, Win, Supr, Inicio, Fin, flechas y F5), Pegar (manda el portapapeles del teléfono y pulsa Ctrl+V), Ocultar y Finalizar.
  - Lo que se copia en el otro equipo llega al portapapeles del teléfono.
- **Recibir asistencia:** el teléfono **todavía no comparte su pantalla**. Si alguien le pide una sesión, la rechaza enseguida con «no acepta solicitudes».

## Límites conocidos

- **TLS 1.3:** el relay solo acepta TLS 1.3, que Android trae desde la versión 10. En Android 7 a 9 la app se registra, pero no puede abrir sesiones. Para eso hay que sumar Conscrypt (biblioteca de Google), que es el paso pendiente.
- **Android como equipo controlado:** requiere MediaProjection para capturar la pantalla, que Android hace confirmar en cada sesión, y un servicio de accesibilidad para los toques. Por eso, en un teléfono el acceso con contraseña no puede ser totalmente sin confirmación.
- **Sin probar en un teléfono:** las pruebas de esta carpeta corren el protocolo y el cliente del relay en la JVM de la PC. La interfaz, MediaCodec y los gestos se prueban en un teléfono.

## Archivos

| Archivo | Qué es |
|---|---|
| `Main.kt` | Pantalla principal: alta, ID, Dar asistencia (ID, contraseña, Conectar o Cancelar) y Ajustes |
| `Sesiones.kt` | Cliente único del relay para toda la app (TLS 1.3 con el nombre del servidor verificado), portapapeles y avisos |
| `Relay.kt` | Conexión con el relay: HELLO, WELCOME, PING, pedido, aceptación, video, control, portapapeles y reconexión. Sin dependencias de Android |
| `Protocolo.kt` | Tramas y mensajes del protocolo Kairos, más la prueba de la contraseña (PBKDF2). Sin dependencias de Android |
| `Visor.kt` | Visor a pantalla completa, gestos, teclado y decodificador VP8 (MediaCodec) |
| `AndroidManifest.xml` | Permisos, versión mínima, actividades |
| `compilar.ps1` | Compila y firma el APK con el SDK de `D:\Android\Sdk`. Toma el logo de `diseno_kairos_remote/marca/` |
| `pruebas/` | `PruebasProtocolo.kt` (bytes idénticos a relay/protocolo.py, más entradas inválidas), `ClientePrueba.kt` (cliente manejado por relay/tests/test_cliente_android.py) y `probar.ps1`, que los compila y corre. Lo llama `scripts\probar-todo.ps1` |

El APK se genera fuera del repositorio, en `%LOCALAPPDATA%\KairosRemote\panel\paquetes`, y apunta siempre a producción (`kairosremote.grupokairosarg.com`).
