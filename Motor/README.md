# Motor · núcleo C++17 de Kairos Remote

Código propio (decisión 013). Expone una API C en `include/kairos/kairos.h` para la interfaz WPF (P/Invoke) y Android (JNI). Protocolo en [PROTOCOLO.md](PROTOCOLO.md). Stack en [../DECISION-TECNOLOGIA.md](../DECISION-TECNOLOGIA.md).

## Contenido actual

- `src/frame.cpp`: cabecera de tramas del protocolo con validación estricta.
- `src/capture_gdi.cpp`: captura del monitor principal con GDI, la ruta de Windows 7.
- `tests/test_main.cpp`: pruebas sin dependencias externas (encuadre, rechazos, barrido de cabeceras y captura).

Todavía no incluye TLS, VP8, red ni sesión. Se agregan en el hito 1 de DECISION-TECNOLOGIA.md.

## Compilar y probar (Windows, VS 2022 Build Tools)

Requiere el instalador `..\Herramientas\instalar-buildtools.ps1`. En esta PC, CMake 3.31 viene con las Build Tools en `D:\BuildTools\VS2022\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin` (agregarlo al PATH o abrir "Developer PowerShell for VS 2022"):

    cmake --preset win7-x64 ; cmake --build --preset win7-x64 ; ctest --preset win7-x64
    cmake --preset win7-x86 ; cmake --build --preset win7-x86 ; ctest --preset win7-x86
    ..\Herramientas\verificar-win7.ps1 build\win7-x64\Release\kairos_core.dll, build\win7-x86\Release\kairos_core.dll

Reglas: MSVC v143 únicamente (CMake detiene la compilación con VS 2026), CRT estático, `_WIN32_WINNT=0x0601`, subsistema 6.01 y advertencias como errores. La prueba definitiva es ejecutar `kairos_tests.exe` en una VM con Windows 7 SP1.
