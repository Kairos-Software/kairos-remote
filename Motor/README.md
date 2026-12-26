# Motor · núcleo C++17 de Kairos Remote

Código propio (decisión 013). Expone una API C en `include/kairos/kairos.h` para la interfaz WPF (P/Invoke) y Android (JNI). Protocolo en [PROTOCOLO.md](PROTOCOLO.md). Stack en [../DECISION-TECNOLOGIA.md](../DECISION-TECNOLOGIA.md).

## Contenido actual

- `src/frame.cpp`: cabecera de tramas del protocolo con validación estricta.
- `src/capture_gdi.cpp`: captura del monitor principal con GDI, la ruta de Windows 7.
- `src/tls.cpp`: cliente TLS 1.3 con clave pública del servidor fijada (Mbed TLS 4.1 LTS). Transporte aportado por el llamador.
- `src/video_vp8.cpp`: codificador y decodificador VP8 en tiempo real (libvpx) con conversión BGRA/I420 propia.
- `src/messages.cpp` y `proto/kairos.proto`: mensajes de sesión con nanopb y validación de contenido.
- `tests/test_main.cpp`: pruebas sin dependencias externas (encuadre, rechazos, barrido de cabeceras y captura).
- `tests/test_tls.cpp`: servidor legítimo, impostor, solo TLS 1.2, fallo de transporte y argumentos.
- `tests/test_video.cpp`: ida y vuelta VP8, fotogramas clave, tamaños impares, datos corruptos y medición con la pantalla real.
- `tests/test_messages.cpp`: ida y vuelta, mensajes hostiles armados a mano y 12 000 decodificaciones aleatorias.

Dependencias, hashes y licencias en [DEPENDENCIAS.md](DEPENDENCIAS.md). Todavía no incluye sockets, relay, máquina de estados de sesión ni control remoto.

## Compilar y probar (Windows, VS 2022 Build Tools)

Requiere `..\Herramientas\instalar-buildtools.ps1`, `..\Herramientas\instalar-nasm-make.ps1`, el entorno de Python de DEPENDENCIAS.md y compilar libvpx una vez por arquitectura (`bash Herramientas/compilar-libvpx.sh x64` y `x86` desde la raíz). En esta PC, CMake 3.31 viene con las Build Tools en `D:\BuildTools\VS2022\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin` (agregarlo al PATH o abrir "Developer PowerShell for VS 2022"):

    cmake --preset win7-x64 ; cmake --build --preset win7-x64 ; ctest --preset win7-x64
    cmake --preset win7-x86 ; cmake --build --preset win7-x86 ; ctest --preset win7-x86
    ..\Herramientas\verificar-win7.ps1 build\win7-x64\Release\kairos_core.dll, build\win7-x86\Release\kairos_core.dll

Reglas: MSVC v143 únicamente (CMake detiene la compilación con VS 2026), CRT estático, `_WIN32_WINNT=0x0601`, subsistema 6.01 y advertencias como errores. La prueba definitiva es ejecutar `kairos_tests.exe` en una VM con Windows 7 SP1.
