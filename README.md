# Kairos Remote

Asistencia remota propia de Kairos Software. Son tres piezas que trabajan juntas:

- **App de Windows (`app_windows/` + `motor/`, C++):** se instala en cada PC desde Windows Vista hasta 11, en 32 y 64 bits. Al abrirla por primera vez se registra sola y muestra su ID de 9 cifras.
- **Panel web (Django, en la raíz):** en kairosremote.grupokairosarg.com. Muestra los equipos registrados, los clientes, las versiones y las descargas, y administra los usuarios con sus roles.
- **App Android (`app_movil/`, Kotlin):** para Android 7 o posterior. Hoy es una versión de laboratorio.

Hoy funcionan el alta automática, la presencia en línea, la administración y la **primera sesión remota «solo ver»** entre dos equipos Windows a través del relay (`relay/`). El control de teclado y mouse todavía no existe. Dónde quedó el trabajo: [docs/CONTINUIDAD.md](docs/CONTINUIDAD.md).

## Tecnologías

| Pieza | Lenguaje y herramientas |
|---|---|
| Panel web | Python 3.13, Django 5.2 LTS y PostgreSQL 17. HTML generado en el servidor, CSS y JavaScript propios, sin bibliotecas externas |
| Relay de sesiones | Python 3.13 con `asyncio` y `ssl` (TLS 1.3), dentro del mismo proyecto Django |
| App de Windows | C++17, Win32 y GDI+. Se compila con Visual Studio 2022 (toolset v141_xp para Vista) y CMake |
| Motor (núcleo de la app) | C++17 con Mbed TLS 4.1 (TLS 1.3), libvpx (video VP8) y nanopb (mensajes) |
| App Android | Kotlin, SDK de Android 36, mínimo Android 7 (API 24) |
| Scripts | PowerShell (Windows), bash y Python |

## Estructura

Cada carpeta tiene su propio `README.md`, que explica qué contiene y para qué sirve.

| Carpeta / archivo | Propósito |
|---|---|
| `proyecto/` | Configuración general de Django: settings, urls, wsgi y carga de los archivos `.env` |
| `dispositivos/` | Panel: equipos (tablero y ficha), clientes, versiones, descargas y configuración del servidor |
| `api/` | API que usan las apps: alta automática (`/api/v1/enroll`), señal de presencia (`/api/v1/heartbeat`) y `/salud/` |
| `usuarios/` | Panel: usuarios, roles y permisos, y «Mi cuenta» |
| `relay/` | Sesiones remotas: el servicio intermediario entre los dos equipos (`manage.py relay`) y la pantalla Sesiones |
| `templates/` | HTML comunes del panel: base, ingreso, íconos y campos |
| `static/` | CSS, JavaScript, logo e ícono del panel |
| `motor/` | Núcleo C++ de la app: TLS, video, mensajes, captura de pantalla y cliente del panel, con sus pruebas |
| `app_windows/` | La aplicación de Windows: ventana, alta, señal e identidad cifrada |
| `app_movil/` | La aplicación Android |
| `scripts/` | Preparar y verificar el entorno, correr todas las pruebas, compilar libvpx y utilidades del panel |
| `despliegue/` | Pasos para publicar el panel en la VPS (piloto) |
| `docs/` | Requisitos, continuidad entre IA, decisiones técnicas, herramientas, plan y VPS |
| `diseno_kairos_remote/` | Marca (logo e ícono), guía de interfaz, ventanas de referencia y maqueta web |
| `archivo/` | Prototipos de etapas anteriores que ya no se usan (se conservan como referencia) |
| `KAIROS SOPORTE/` | Programa de ejemplo usado solo como referencia de funciones. No es parte del producto, no se modifica y no está en git |
| `manage.py` | Comando principal de Django |
| `requirements.txt` | Bibliotecas de Python del panel |
| `.env.example` | Plantilla de las variables de entorno del panel, sin secretos |
| `AGENTS.md` / `CLAUDE.md` | Reglas de trabajo comunes para Claude y ChatGPT/Codex |

## Variables de entorno (.env)

Solo las usa el panel web. La app de Windows no usa variables de entorno.

| Archivo | Propósito | ¿Va al repositorio? |
|---|---|---|
| `.env` | Solo indica el entorno: `KAIROS_ENTORNO=desarrollo`, `produccion` o `prueba` | No |
| `.env.desarrollo` | Datos para trabajar en la PC. Es opcional: sin él, todo funciona igual | No |
| `.env.produccion` | Datos del servidor | No, nunca |
| `.env.example` | Plantilla con todas las variables explicadas, sin secretos | **Sí** |

- **En desarrollo, con el PostgreSQL embebido, no hace falta crear ninguno.** Las claves se generan solas en `%LOCALAPPDATA%\KairosRemote\panel\`, fuera del proyecto.
- **En producción son obligatorias** `KAIROS_SECRET_KEY` y `KAIROS_DB_CLAVE`. Un `KAIROS_ENTORNO` mal escrito impide arrancar.
- Las variables definidas en el sistema tienen prioridad sobre los archivos `.env`.

## Solo el panel web (lo mínimo)

Para trabajar en el panel alcanzan Python 3.13 y PostgreSQL 17 o posterior instalado como servicio. No hacen falta Visual Studio, Node ni Android.

```powershell
python -m venv entorno
.\entorno\Scripts\python.exe -m pip install -r requirements.txt
# Crear .env (KAIROS_ENTORNO=desarrollo) y .env.desarrollo a partir de .env.example, con
# KAIROS_DB_PUERTO=5432 y una KAIROS_DB_CLAVE inventada. Después:
.\entorno\Scripts\python.exe scripts\crear_base_local.py   # pide la contraseña de "postgres"
.\entorno\Scripts\python.exe manage.py migrate
.\entorno\Scripts\python.exe manage.py createsuperuser
.\entorno\Scripts\python.exe manage.py runserver 127.0.0.1:8770
```

Si en la PC está el PostgreSQL embebido de desarrollo (`scripts\pg_local.py iniciar`, puerto 55440) en lugar del servicio, el mismo `entorno` se conecta a esa base: `.env.desarrollo` lleva `KAIROS_DB_PUERTO=55440` sin `KAIROS_DB_CLAVE` (se lee de `%LOCALAPPDATA%\KairosRemote\panel\pg.secret`), y `crear_base_local.py` no hace falta.

## Puesta en marcha completa (panel, motor y apps)

```powershell
# 1. Instalar herramientas: VS 2022 Build Tools, Python, Node, PostgreSQL de desarrollo, Android
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\preparar-entorno.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\verificar-entorno.ps1

# 2. Panel web
$py = "$env:LOCALAPPDATA\KairosRemote\herramientas\panel-venv\Scripts\python.exe"
& $py scripts\pg_local.py iniciar      # PostgreSQL solo en 127.0.0.1:55440
& $py manage.py migrate
& $py manage.py createsuperuser        # cuenta local de prueba
& $py manage.py runserver 127.0.0.1:8770
& $py manage.py relay                  # en otra terminal: relay de sesiones en 127.0.0.1:8443

# 3. App de Windows (en otra terminal)
cd motor
cmake --preset vista-x86
cmake --build --preset vista-x86
.\build\vista-x86\Release\KairosRemote.exe --panel http://127.0.0.1:8770 --datos $env:TEMP\kr-prueba
```

En el paso 3, `cmake` es el que viene con las Build Tools (ver [docs/HERRAMIENTAS.md](docs/HERRAMIENTAS.md)). Hay atajos en `scripts\`: «Abrir Panel Kairos.cmd» y «Probar Kairos Windows.cmd».

## Probar todo

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File scripts\probar-todo.ps1
```

Compila y prueba el panel (Django), el motor y la app de Windows en sus cuatro variantes (Vista y 7, 32 y 64 bits), y verifica que los binarios funcionen en Vista. Debe terminar en **TODO OK**.

## Documentos

- [docs/CONTINUIDAD.md](docs/CONTINUIDAD.md): estado actual y bitácora de cada intervención.
- [docs/REQUISITOS.md](docs/REQUISITOS.md): requisitos del propietario.
- [docs/DECISION-TECNOLOGIA.md](docs/DECISION-TECNOLOGIA.md): por qué se eligió cada tecnología.
- [docs/PANEL.md](docs/PANEL.md): el panel y el contrato de la API.
- [docs/HERRAMIENTAS.md](docs/HERRAMIENTAS.md): herramientas, versiones y problemas conocidos.
- [diseno_kairos_remote/GUIA-INTERFAZ.md](diseno_kairos_remote/GUIA-INTERFAZ.md): diseño «Nébula».
