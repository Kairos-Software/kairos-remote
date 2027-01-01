# Kairos Remote · Herramientas de desarrollo

Claude y ChatGPT/Codex usan **las mismas herramientas, versiones y rutas**. No instalar otras versiones por cuenta propia. Si hace falta una herramienta nueva:
1. Elegir una versión publicada hace más de dos semanas.
2. Agregarla a `scripts/preparar-entorno.ps1` y a `scripts/verificar-entorno.ps1`.
3. Agregarla a esta tabla.
4. Registrarla en CONTINUIDAD.md.

## Preparar, verificar y probar (los tres comandos)

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\preparar-entorno.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\verificar-entorno.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\probar-todo.ps1
```

- `preparar-entorno.ps1` es idempotente: instala solo lo que falta. Pide confirmación para aceptar licencias, y Windows pide permiso de administrador para Visual Studio. Con `-SinAndroid` omite JDK, SDK y NDK.
- `verificar-entorno.ps1` lista cada herramienta con su versión y sale con código 1 si falta alguna.
- `probar-todo.ps1` compila y prueba todo: registros, motor en x64 y x86, y compatibilidad de los binarios con Windows. Termina con un resumen para copiar en CONTINUIDAD.md.

## Inventario

| Herramienta | Versión fijada | Ruta | Para qué | Licencia |
|---|---|---|---|---|
| Visual Studio 2022 Build Tools | 17.14, MSVC 14.44 (v143) | `D:\BuildTools\VS2022` | Compilar el motor y la app de Windows | Licencia de Microsoft (la acepta el usuario) |
| Toolset v141_xp (VS 2017) | Componente `Microsoft.VisualStudio.Component.WinXP` | Dentro de Build Tools | Binarios que carguen en **Windows Vista** (la STL de v143 exige Windows 7) | Ídem |
| CMake | 3.31.6 (incluido en Build Tools) | `...\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin` | Compilar el motor | BSD-3 |
| Windows SDK | 10.0.22621 | Build Tools | Encabezados de Windows (con `_WIN32_WINNT` del mínimo) | Microsoft |
| NASM | 3.02 | `C:\Program Files\NASM` | Ensamblador de libvpx | BSD-2 |
| GNU make (ezwinports) | 4.4.1 | Alias de winget `make` | `configure` de libvpx | GPL-3.0 |
| Git for Windows (Git Bash) | 2.56 | `C:\Program Files\Git` | Control de versiones y scripts `.sh` | GPL-2.0 |
| Python | 3.13 | `%LOCALAPPDATA%\Programs\Python\Python313` | Entornos aislados de abajo | PSF |
| Entorno generador nanopb | protobuf 7.37.0, grpcio-tools 1.86.0 (`scripts/requirements-generador.txt`) | `%LOCALAPPDATA%\KairosRemote\herramientas\nanopb-venv` | Generar `kairos.pb.c/h` al compilar | BSD-3 / Apache-2.0 |
| Cifrado de fichas | [cryptography 50.0.2](https://pypi.org/project/cryptography/50.0.2/) · 30/09/2026 | panel-venv · SHA-256 cp311-abi3-win_amd64 `7afa5a6602a9f29af1f3a2965f831bae7c9d5d597b7cbb716d41ab3b7d89879c` | Fernet | Apache-2.0 / BSD-3 |
| Entorno del panel | `requirements.txt`: Django 5.2.20 LTS, psycopg 3.3.10 | `%LOCALAPPDATA%\KairosRemote\herramientas\panel-venv` | Panel web y API | BSD-3 / LGPL-3.0 |
| Entorno del panel (alternativa mínima) | Igual, más gunicorn 26.2.0 solo en Linux | `entorno\` en la raíz, fuera de git | Panel con el PostgreSQL 17 del sistema (5432) | BSD-3 / LGPL-3.0 / MIT |
| PostgreSQL de desarrollo | 17.12 (binarios embebidos `@embedded-postgres/windows-x64@17.12.0-beta.19`) | `%LOCALAPPDATA%\KairosRemote\lab` (binarios), `...\panel\pgdata` (datos del panel, puerto 55440) | Pruebas del panel y del laboratorio | PostgreSQL |
| Node.js | 26.x | Sistema | Registro central de laboratorio (`archivo/registro_laboratorio/Central`) | MIT |
| JDK | Microsoft OpenJDK 17 | `C:\Program Files\Microsoft\jdk-17*` | Gradle y SDK de Android | GPL-2.0 + Classpath |
| Android cmdline-tools | 24.0 (SHA-1 verificado), incluye el «Android CLI» (`android.exe`) | `D:\Android\Sdk\cmdline-tools\latest` | Instalar paquetes del SDK (`android --no-metrics sdk install ...`; sdkmanager está obsoleto) | Términos del SDK de Android: https://developer.android.com/studio/terms |
| Paquetes de Android | `scripts/android-paquetes.txt`: platform-tools, platforms/android-36, build-tools/36.0.0, ndk/29.0.14206865 (r29), cmake/3.31.6 | `D:\Android\Sdk` | App Android y motor por JNI | Ídem |
| Android platform-tools (adb) | 37.0.3 (`adb` 1.0.41) | `D:\Android\Sdk\platform-tools`, en el PATH del usuario (entrada 050) | Instalar y probar la app en un celular por USB (`scripts\android-usb.ps1`) | Ídem |
| Gradle | [9.9.4](https://services.gradle.org/distributions/gradle-9.9.4-bin.zip) · 10/12/2026 · SHA-256 oficial verificado `b2e9488498a2495d12f499d55c9a16fc48b1961ef051d384e13276e333de9f9b` | `%LOCALAPPDATA%\KairosRemote\herramientas\gradle-9.9.4`, `bin` en el PATH del usuario (entrada 050) | A disposición del propietario y de Codex para probar Android. La app no lo usa: se compila con `app_movil\compilar.ps1` | Apache-2.0 |

**Asistentes de programación (entrada 059).** Claude coordina y reparte tareas a otras IA por línea de comandos, cada una en una copia aparte del repositorio (`git worktree`), sin commits; Claude revisa, prueba y publica.

| Herramienta | Versión | Instalación | Cómo se llama | Estado |
|---|---|---|---|---|
| Codex CLI (OpenAI) | la instalada por el propietario | `%APPDATA%\npm\codex` | `codex exec -s workspace-write --skip-git-repo-check -c 'approval_policy="never"' -C <copia> - < encargo.md` | En uso desde la entrada 038; cuota propia que se agota y se renueva |
| Gemini CLI (Google) | 0.72.0 | `%APPDATA%\npm\gemini` (npm `@google/gemini-cli`) | `gemini --skip-trust -p "<pedido>"` desde la copia (para editar archivos, `--approval-mode yolo`) | Funciona con la clave de API `GEMINI_API_KEY` (variable del usuario, nunca en Git). El acceso con cuenta personal de Google ya no está permitido por Google; `~/.gemini/settings.json` usa `gemini-api-key` (copia anterior en `settings.json.bak-kairos`) |
| GitHub Copilot CLI | [1.0.128](https://www.npmjs.com/package/@github/copilot) · 16/12/2026 | `%APPDATA%\npm\copilot` (npm `@github/copilot`); en PowerShell usar `copilot.cmd` (la política de ejecución bloquea los `.ps1`) | `copilot.cmd -p "<pedido>"` desde la copia | Sesión iniciada con la cuenta `kairoscomerciales-hash`, que tiene **Copilot Free**: GitHub responde 403 «not authorized to use this Copilot feature» al pedir los modelos, aunque la política «Copilot CLI» figura habilitada. Hace falta un plan pago (Copilot Pro o superior) o una cuenta que lo tenga |

**Variables del usuario de Windows (entrada 050)**, para que las encuentren Codex, PowerShell y cualquier terminal nueva (las ya abiertas hay que cerrarlas):
- `JAVA_HOME` = `C:\Program Files\Microsoft\jdk-17.0.21.103-hotspot`;
- `ANDROID_HOME` y `ANDROID_SDK_ROOT` = `D:\Android\Sdk`;
- `PATH` del usuario con `D:\Android\Sdk\platform-tools` y `%LOCALAPPDATA%\KairosRemote\herramientas\gradle-9.9.4in`.

**Probar Android en un celular por USB:** ver «Android por USB» en scripts/README.md.

Las bibliotecas que se compilan dentro del producto (Mbed TLS, libvpx, nanopb), con hash y licencia, están en [motor/DEPENDENCIAS.md](../motor/DEPENDENCIAS.md).

## Problemas conocidos y su solución

| Síntoma | Causa | Solución aplicada |
|---|---|---|
| El instalador de VS termina con código 8006 | Quedan procesos de MSBuild de compilaciones anteriores | `preparar-entorno.ps1` los cierra, y `probar-todo.ps1` usa `MSBUILDDISABLENODEREUSE=1` |
| libvpx: `No rule to make target '/d/PROYECTOS'` | Sus makefiles no admiten espacios | Se compila en `%LOCALAPPDATA%\KairosRemote\obra` |
| libvpx: make no encuentra `/c/Users/...` | make nativo de Windows | Rutas en formato `C:/...` (`cygpath -m`) |
| `cl.exe` recibe `C:/Program Files/Git/D_WIN32...` | Git Bash convierte `/D...` en ruta | Usar `-D` en lugar de `/D` |
| libvpx enlaza con cientos de símbolos sin resolver | `cmd.exe` corta a 8191 caracteres la lista de fuentes | El script usa `make -n` y bash, y luego controla las fuentes clave |
| `openssl req -subj "/CN=..."` falla en Git Bash | Conversión de rutas | `MSYS_NO_PATHCONV=1` |
| Certificado de prueba del relay | La app solo confía en raíces que trae o en `--ca-prueba` | `openssl` de Git for Windows genera una CA y un certificado para `localhost` fuera del repositorio (relay/README.md) |
| Texto con `\b` u otros escapes dañado al editar con Python | Cadenas sin `r''` | Usar cadenas crudas. `git grep -P '[\x00-\x08]'` detecta caracteres de control |
| Script `.ps1` con acentos falla en Windows 7 | PowerShell 5.1 lee como ANSI | Los `.ps1` se escriben en ASCII; la documentación sí lleva acentos |
| `objbase.h(239) error C2760` con v141_xp | El SDK 7.1A no admite `/permissive-` | CMake aplica `/permissive-` solo con v143 |
| C4505 en `vpx/vp8cx.h` con v141_xp | VS 2017 no tiene `/external:` | `#pragma warning(disable : 4505)` en `video_vp8.cpp` |
| No aparece la carpeta de v141_xp en `...\VC\v170` | VS la registra en `...\VC\v150` | Los scripts buscan en v150 |
| MSBuild: `error MSB1016` | PowerShell 5.1 parte `-v:minimal` | Se pasa como `'-v:minimal'` |
| `Falta libvpx en .../libvpx/x64` tras cambiar de carpeta | Valor viejo en la caché de CMake | La ruta ya no se guarda en caché |
| Captura «OMITIDA» o `captura GDI: 0x0` | PC bloqueada o aviso de UAC: el escritorio visible es el seguro | Desbloquear y repetir. A futuro, el servicio deberá capturar Winlogon |
| Captura «OMITIDA (sesión remota...)» | Sesión de escritorio remoto con la ventana del cliente minimizada: no hay superficie y BitBlt falla | Restaurar la ventana de RDP y repetir. La prueba lo informa como omitida |
| `shlobj.h(1151): warning C4091` con v141_xp | Encabezado del SDK 7.1A con un compilador nuevo | `#pragma warning(disable : 4091)` solo alrededor de ese include (`app_windows/src/identidad.cpp`) |
| `manifest authoring warning 81010002: Unrecognized Element "dpiAwareness"` con v141_xp | El `mt.exe` del SDK 7.1A es anterior a ese elemento | Es solo un aviso: el elemento queda dentro del `.exe` (verificado) y Windows 10 lo usa |
| `pg_local.py iniciar` no termina nunca | `pg_ctl start` deja el servidor heredando las tuberías de subprocess | `pg_ctl start` se ejecuta sin capturar la salida (va a `postgres.log`) |
| `FileNotFoundError` al crear la base | El paquete embebido no trae `psql.exe` | La base se crea con psycopg |
| probar-todo falla en «PostgreSQL de desarrollo» o «Registro central de laboratorio» (`pg_ctl: el servidor no se detiene`) y `postgres.log` repite `could not rename file "pg_wal/...": Permission denied` | Algo de Windows bloquea los archivos WAL viejos (lo más probable, el análisis en tiempo real del antivirus). Cada intento tarda unos 11 s y el apagado supera los 60 s de `pg_ctl` (entradas 033 a 035) | `probar-todo.ps1` define `PGCTLTIMEOUT=300` (entrada 035) para que `pg_ctl` espere más que los 60 s habituales. Si igual queda trabado: `scripts\pg_local.py detener`, esperar a que no quede ningún `postgres.exe` de `KairosRemote` y volver a iniciar. Excluir `%LOCALAPPDATA%\KairosRemote` del antivirus lo evitaría, pero lo decide el propietario |
| La búsqueda no encuentra «Óptica» buscando «óptica» | Configuración regional `C`: solo distingue mayúsculas en ASCII | El clúster se crea con `--locale-provider=builtin --builtin-locale=C.UTF-8` |
| sdkmanager: `Package platforms not found` o muestra su ayuda | sdkmanager 24.0 está obsoleto, `;` en nombres pasados a un `.bat` y no acepta `--no-metrics` | Se usa el Android CLI (`android.exe --no-metrics --sdk=... sdk install nombre/version`) |
| El CLI descarga «Android CLI» y muestra un aviso de métricas | Google recolecta estadísticas de uso salvo `--no-metrics` | Siempre se pasa `--no-metrics` |

## Para ChatGPT sin acceso a esta PC

ChatGPT en el navegador no puede instalar ni ejecutar nada en esta PC. En ese caso:
- Le pide al usuario que ejecute los tres comandos de arriba y que pegue la salida.
- Nunca supone que una prueba pasó sin ver su resultado.
- Codex con acceso al repositorio usa los mismos scripts.

## 026 · Android
JDK 17, SDK 36, build-tools 36.0.0 y Kotlin 2.2.10 de https://github.com/JetBrains/kotlin/releases/download/v2.2.10/kotlin-compiler-2.2.10.zip. SHA-256 verificado 302d1d8e671e5c3207e6ed62ff11fb555462a628e22a1158254dcaaf7e7394bc. Extraer en %LOCALAPPDATA%/KairosRemote/herramientas/k26 y ejecutar app_movil/compilar.ps1. Usar solo para laboratorio, clave de prueba local fuera de Git.
