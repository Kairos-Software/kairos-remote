# scripts/ · Entorno, pruebas y utilidades

Los `.ps1` se escriben en ASCII y con fin de línea CRLF, para que funcionen en el PowerShell 5.1 de Windows 7.

| Archivo | Para qué |
|---|---|
| `preparar-entorno.ps1` | Instala todas las herramientas: VS 2022 Build Tools con v141_xp, NASM, make, Python con sus entornos, Node, PostgreSQL de desarrollo, JDK y SDK de Android |
| `verificar-entorno.ps1` | Muestra qué herramientas están instaladas y cuáles faltan |
| `probar-todo.ps1` | Compila y prueba todo. Debe terminar en TODO OK; se corre antes y después de cada intervención |
| `verificar-windows.ps1` | Comprueba que un `.exe` o `.dll` cargue en Vista o 7 (subsistema y funciones importadas) |
| `compilar-libvpx.sh` | Compila libvpx (video VP8) por arquitectura y toolset. Se corre desde Git Bash |
| `instalar-buildtools.ps1`, `instalar-nasm-make.ps1` | Instaladores puntuales que usa `preparar-entorno.ps1` |
| `requirements-generador.txt`, `android-paquetes.txt` | Versiones fijadas del generador de nanopb y de los paquetes del SDK de Android |
| `pg_local.py` | PostgreSQL de desarrollo: `iniciar`, `detener` o `estado` (solo 127.0.0.1:55440) |
| `crear_base_local.py` | Crea la base de desarrollo en el PostgreSQL instalado como servicio, según `.env.desarrollo` |
| `prueba_windows.py` | Levanta el panel de prueba en el puerto 8771 (lo usa «Abrir Panel Kairos.cmd») |
| `simular_dispositivo.py` | Simula un equipo que se da de alta y envía señales, sin compilar la app |
| `empaquetar_prueba.py` | Arma los ZIP de **laboratorio** de Windows (apuntan a esta PC). Producción nunca los sirve |
| `empaquetar_produccion.py` | Arma los ZIP de **producción** (`KairosRemote-windows-x86/x64.zip`, con `.sha256` y `.version`) desde los binarios vista-x86 y vista-x64 (entrada 035). Ver despliegue/README.md |
| `verificar_prueba.py` | Comprueba que el panel de prueba responda |
| `Abrir Panel Kairos.cmd` | Atajo: abre el panel de prueba en el navegador |
| `Probar Kairos Windows.cmd` | Atajo: abre la app de Windows (vista-x86) apuntando al panel de prueba |
| `android-usb.ps1` | Instala la app Android (y con `-Control` el complemento) en el celular conectado por USB, verifica el SHA-256 y la abre. `-Compilar` compila antes y `-Registro` muestra el registro de la app (entrada 050) |
| `Probar Android por USB.cmd` | Atajo: instala la app y el complemento en el celular por USB |

## Android por USB (entrada 050)

1. En el celular, una sola vez: Ajustes → Acerca del teléfono → tocar 7 veces «Número de compilación». Después, Ajustes → Sistema → Opciones de desarrollador → activar «Depuración por USB».
2. Conectar el cable, desbloquear el celular y aceptar «¿Permitir depuración por USB?» (marcar «Permitir siempre desde esta computadora»).
3. Doble clic en `scripts\Probar Android por USB.cmd`, o `powershell -NoProfile -ExecutionPolicy Bypass -File scripts\android-usb.ps1 -Control -Registro` para ver también el registro.
4. Si avisa que la versión del celular está firmada con otra clave, desinstalarla una vez desde el celular y volver a ejecutar.

Los APK salen de `app_movil\compilar.ps1` (los deja en `%LOCALAPPDATA%\KairosRemote\panel\paquetes`). Codex puede usar `adb`, `java` y `gradle` directamente: quedan en el PATH del usuario (docs/HERRAMIENTAS.md).
