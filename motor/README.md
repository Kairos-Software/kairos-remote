# Motor · núcleo C++17 de Kairos Remote

Código propio (decisión 013). Expone una API C en `include/kairos/kairos.h` que usa la [app Win32](../app_windows/). Protocolo en [PROTOCOLO.md](PROTOCOLO.md). Stack en [../DECISION-TECNOLOGIA.md](../docs/DECISION-TECNOLOGIA.md).

Desde la versión 0.3.0, `kr_msg_session_accept.platform` identifica al equipo asistido. El motor devuelve `KR_PLATFORM_WINDOWS` (1), `KR_PLATFORM_ANDROID` (2) o `KR_PLATFORM_UNSPECIFIED` (0) si el campo falta o es desconocido. En 0.4.0 el motor se enlaza estáticamente. Al actualizar la biblioteca hay que recompilar los clientes con el encabezado nuevo, que amplía `kr_panel_reply` con la cuenta y el nombre en UTF-8.

## Contenido actual

- `src/frame.cpp`: cabecera de tramas del protocolo con validación estricta.
- `src/capture_gdi.cpp` y `src/capture_dxgi.cpp` capturan el monitor principal con Desktop Duplication cuando está disponible y GDI como respaldo. D3D11 se carga en ejecución desde el directorio de sistema.
- `src/tls.cpp`: cliente TLS 1.3 (Mbed TLS 4.1 LTS) con dos modos: clave pública del servidor fijada (servicio Kairos) o cadena validada contra autoridades propias (panel web). Transporte aportado por el llamador. También `kr_random_bytes`.
- `src/panel.cpp`: arma las peticiones de alta, señal, vinculación y desvinculación del panel (HTTP/1.0 + JSON) y valida sus respuestas (estado, cabeceras, tamaño, JSON y código de 9 cifras).
- `src/video_vp8.cpp`: codificador y decodificador VP8 en tiempo real (libvpx) con conversión BGRA/I420 propia.
- `src/messages.cpp` y `proto/kairos.proto`: mensajes de sesión con nanopb y validación de contenido.
- `tests/test_main.cpp`: pruebas sin dependencias externas (encuadre, rechazos, barrido de cabeceras y captura).
- `tests/test_tls.cpp`: servidor legítimo, impostor, solo TLS 1.2, fallo de transporte y argumentos; con autoridades: cadenas EC y RSA con intermedio, nombre distinto, vencido, autoridad desconocida y falta de intermedio.
- `tests/test_panel.cpp`: peticiones (escape, recorte por caracteres, inyección de cabeceras, UTF-8 inválido) y respuestas (cada prefijo incompleto, 2 000 respuestas al azar, JSON hostil y límites).
- `tests/test_video.cpp`: ida y vuelta VP8, cambio de resolución en un cuadro clave con el mismo decodificador, tamaños impares, datos corruptos y medición con la pantalla real.
- `tests/test_messages.cpp`: ida y vuelta, bytes de SESSION_ACCEPT y compatibilidad con versiones anteriores, mensajes hostiles armados a mano y 12 000 decodificaciones aleatorias.
- `tests/test_control.cpp`: sesiones de la app Win32 contra un relay local simulado, permisos, portapapeles en ambos roles y reinicio de la plataforma al finalizar. El modo `--fps` mide codificación y envío de una escena sintética en loopback.
- `tests/test_ui.cpp` comprueba ventanas y controles Win32 ocultos sin iniciar la conexión.

Dependencias, hashes y licencias en [DEPENDENCIAS.md](DEPENDENCIAS.md). La [app de Windows](../app_windows/) administra los sockets, el estado de sesión y el control remoto.

## Compilar y probar (Windows, VS 2022 Build Tools)

Requiere `..\scripts\instalar-buildtools.ps1`, `..\scripts\instalar-nasm-make.ps1`, el entorno de Python de DEPENDENCIAS.md y compilar libvpx una vez por arquitectura (`bash scripts/compilar-libvpx.sh x64` y `x86` desde la raíz). En esta PC, CMake 3.31 viene con las Build Tools en `D:\BuildTools\VS2022\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin` (agregarlo al PATH o abrir "Developer PowerShell for VS 2022"):

Lo más simple es `..\scripts\probar-todo.ps1`, que hace todo. A mano:

    cmake --preset vista-x64 ; cmake --build --preset vista-x64 ; ctest --preset vista-x64
    (igual con vista-x86, win7-x64 y win7-x86)
    ..\scripts\verificar-windows.ps1 -Minimo vista -Archivos build\vista-x64\Release\KairosRemote.exe

| Preset | Toolset | Mínimo | Uso |
|---|---|---|---|
| vista-x64, vista-x86 | v141_xp (VS 2017) | Vista SP2 (`_WIN32_WINNT=0x0600`, subsistema 6.00) | Producto |
| win7-x64, win7-x86 | v143 (VS 2022) | Windows 7 SP1 (0x0601, 6.01) | Pruebas con compilador moderno y `/permissive-` |

Reglas: CRT estático, advertencias como errores, VS 2026 no se usa (CMake lo rechaza) y Vista exige v141_xp (CMake lo exige). La prueba definitiva es ejecutar los `.exe` de prueba en máquinas virtuales con Vista SP2 y 7 SP1.
