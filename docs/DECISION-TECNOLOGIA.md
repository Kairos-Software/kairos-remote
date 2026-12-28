# Kairos Remote · Decisión de tecnología

## Vigente desde la entrada 031 (2026-12-28): relay en Python

El propietario aprobó escribir el servicio de encuentro y retransmisión (relay) **en Python, dentro del mismo repositorio** (app `relay/`, `manage.py relay`). Reemplaza a Node.js, que figuraba en la tabla de la entrada 015.
- Usa `asyncio` y `ssl` de Python, sin bibliotecas nuevas, y la misma base PostgreSQL y los mismos modelos del panel.
- Se publica junto con el panel y no suma herramientas en la VPS.
- Si las mediciones de carga no alcanzan, se reescribe en Go o Rust, con el mismo protocolo (motor/PROTOCOLO.md).
- Hoy el TLS termina en el relay. El cifrado de punta a punta (X25519 con libsodium) sigue previsto.

## Vigente desde la entrada 020 (2026-12-26): Windows Vista y panel web

El propietario agregó **Windows Vista** al mínimo obligatorio, junto con 7, 10 y 11 en 32 y 64 bits y Android 7 o superior. También pidió un panel web propio en kairosremote.grupokairosarg.com con alta automática de dispositivos (ver REQUISITOS.md). Comprobado en esta PC, Vista obliga a tres cambios:

| Pieza aprobada en 015/016 | Problema con Vista (verificado) | Decisión 020 |
|---|---|---|
| MSVC v143 (VS 2022) | `yvals_core.h` de MSVC 14.44 dice: "The earliest Windows supported by this implementation is Windows 7" | El instalador y la app de Windows se compilan con el **toolset v141_xp** (VS 2017), que soporta XP y Vista oficialmente y está incluido en las Build Tools 2022. La biblioteca de Mbed TLS ya se prueba con el compilador de VS 2017. v143 queda para pruebas y herramientas internas. El mínimo pasa a `_WIN32_WINNT=0x0600` y subsistema 6.00 |
| Interfaz WPF sobre .NET Framework 4.8 | .NET 4.8 no se instala en Vista; la última versión para Vista es la 4.6, sin soporte desde 2022 | **Interfaz Win32 nativa en C++** (aprobada por el propietario): un solo `.exe` por arquitectura, dibujado con GDI+ (disponible en Vista), consciente del DPI, maximizado y adaptable. No requiere instalar .NET |
| Mbed TLS: `BCryptGenRandom(NULL, ..., BCRYPT_USE_SYSTEM_PREFERRED_RNG)` | Esa bandera no existe en Vista, así que el TLS fallaría al generar números aleatorios | Aportar una fuente de entropía propia: `BCryptOpenAlgorithmProvider(BCRYPT_RNG_ALGORITHM)` más `BCryptGenRandom` con ese manejador, que funciona en Vista, mediante la configuración de entropía de TF-PSA-Crypto. Se probará en Vista |

Servidor (aprobado por el propietario): **panel web y API de dispositivos en Django + PostgreSQL**, porque la VPS ya ejecuta Django con Gunicorn y Nginx. El registro central de laboratorio en Node se porta a Django con las mismas pruebas (idempotencia, unicidad atómica, colisiones, bajas sin reutilización). El relay de sesiones se decidirá al medir; en el servidor no rige la restricción de Vista.

Alta automática (diseño):
1. La aplicación genera su identidad en el primer arranque y llama a `POST /api/v1/enroll`.
2. El servicio crea la instalación y reserva el ID de forma atómica.
3. El panel la muestra como "Sin asignar".
Inscribirse no da acceso a nada. El servicio limita la frecuencia de altas por IP para que no puedan llenar el panel con altas falsas.

### Conexión de la app con el panel (entrada 022)

| Pieza | Decisión | Motivo |
|---|---|---|
| HTTP | Cliente propio mínimo: el motor arma la petición HTTP/1.0 y valida la respuesta (`kr_panel_*`); la app aporta el socket (Winsock) | **No se usa WinHTTP**: en Windows Vista no negocia TLS 1.2 ni 1.3, así que no podría conectarse a un servidor HTTPS actual. HTTP/1.0 con `Connection: close` evita respuestas fragmentadas y conexiones persistentes |
| TLS | El mismo Mbed TLS 4.1 del motor, solo TLS 1.3, con un segundo modo de confianza (`kr_tls_client_new_ca`): cadena validada contra raíces incluidas en la app, vigencia y nombre | El certificado del panel se renueva solo, así que fijar la clave no sirve. No se usa el almacén de Windows, que en Vista y 7 está desactualizado. Raíces: ISRG Root X1 y X2 (Let's Encrypt) |
| Identidad | Token de 32 bytes del generador del motor, guardado con DPAPI en `%LOCALAPPDATA%` | DPAPI existe desde Windows 2000. Con el servicio y el instalador pasará a `%ProgramData%` con alcance de máquina |
| Servidor | El panel debe ofrecer **TLS 1.3** con un certificado de Let's Encrypt | Si se usa otra autoridad, hay que agregar su raíz en `app_windows/src/raices_panel.h` |

Las secciones siguientes son el análisis de 015 y se mantienen como historial. Donde digan WPF o .NET 4.8, rige lo anterior.

---

**Entrada 015 · 2026-12-26 · Claude**

- **Requisito fijado por el propietario:** Windows 7 SP1 o superior y Android 7 (API 24) o superior. Ambos son obligatorios.
- **Estado del stack:** aprobado por el propietario el 2026-12-26 (entrada 016).
- **Alcance:** la decisión 013 sigue vigente: motor y protocolo propios, sin código de terceros de asistencia remota. Ningún componente de este documento proviene del ejemplo KAIROS SOPORTE.

## 1. Qué descarta el requisito de Windows 7

| Tecnología | Motivo |
|---|---|
| Rust ≥ 1.78 y Go ≥ 1.21 | Exigen Windows 10 (Rust) y Windows 8 (Go). Fijar compiladores viejos deja dependencias sin parches. El target `win7` de Rust es de nivel 3 y requiere nightly. |
| WebView2 / Edge, Tauri, Electron ≥ 23 | Chromium dejó Windows 7 en la versión 109 (enero de 2023). |
| Flutter de escritorio actual | Las versiones vigentes solo soportan Windows 10 o superior. |
| Qt 6 | Windows 10 o superior. Qt 5.15 de código abierto ya no recibe parches. |
| DXGI Desktop Duplication como única captura | No existe en Windows 7. Hace falta un respaldo con GDI. |

Consecuencia: la demo HTML (diseño 4) pasa a ser la **especificación visual**, no el código de la interfaz final. En Windows 7 no hay un motor web moderno con soporte.

## 2. Stack propuesto

```
             ┌──────────────── Núcleo C++17 (una sola base) ────────────────┐
             │ protocolo de sesión · TLS 1.3 · códec VP8 · red · permisos   │
             └───────┬───────────────────────────────────┬──────────────────┘
   Windows 7 SP1+    │ C ABI (DLL)                       │ JNI       Android 7+
  ┌──────────────────┴────────────┐       ┌──────────────┴─────────────────────┐
  │ Interfaz WPF .NET Framework 4.8│       │ Interfaz Kotlin + Jetpack Compose  │
  │ Servicio Windows (SYSTEM)      │       │ MediaProjection + MediaCodec       │
  │ Captura GDI (7) / DXGI (8+)    │       │ AccessibilityService (gestos)      │
  └────────────────────────────────┘       └────────────────────────────────────┘
                     │            TLS sobre TCP (fase 1)             │
                     └──────────────► VPS Linux ◄────────────────────┘
                        Node.js: registro (existente), señalización y relay
                        PostgreSQL: registro, sesiones y auditoría
```

| Capa | Elección | Por qué |
|---|---|---|
| Núcleo del motor | **C++17** compilado con MSVC (CRT estático, `_WIN32_WINNT=0x0601`, x86 y x64) y con Android NDK (minSdk 24; arm64-v8a, armeabi-v7a, x86_64) | Es el único lenguaje con soporte de primera clase en los dos mínimos sin fijar herramientas obsoletas. Se escribe una vez y sirve para ambas plataformas. |
| Cifrado de transporte | **TLS 1.3 con Mbed TLS 3.x** (Apache-2.0), integrado en el núcleo | Es un estándar mantenido. No depende del Schannel de Windows 7 ni de su almacén de certificados desactualizado. La clave del servidor queda fijada en el cliente. |
| Firmas y claves | **libsodium** (ISC): Ed25519 para manifiestos de actualización, X25519 si se agrega cifrado de extremo a extremo sobre el relay | Biblioteca pequeña y auditada. Compila en Windows 7 y en Android. |
| Mensajes | **Protocol Buffers**: nanopb en el núcleo, protobufjs en el servidor | Esquema versionado y parser acotado. Facilita las pruebas de fuzzing. |
| Video | **VP8 con libvpx** (BSD) por software. Más adelante, H.264 por hardware: MediaCodec en Android y Media Foundation en Windows | VP8 funciona igual en todos los equipos. El hardware es una optimización posterior. |
| Captura en Windows | GDI BitBlt (7) y DXGI Desktop Duplication (8+), detectada en ejecución | Windows 7 obliga al respaldo con GDI. |
| Control en Windows | `SendInput` desde un **servicio Windows** que lanza un ayudante en la sesión del usuario | Permite el escritorio seguro (UAC) y el reinicio con permisos acordes. Funciona en Windows 7. |
| Interfaz de Windows | **WPF sobre .NET Framework 4.8**. El video se dibuja en C++ con Direct3D en un `HwndHost` | Admite el diseño 4 (oscuro, degradados, paneles) y corre en Windows 7 SP1. Se desarrolla con Visual Studio 2022. |
| Android | **Kotlin + Jetpack Compose**. Captura con MediaProjection (API 21+) y control con AccessibilityService `dispatchGesture` (API 24+) | API 24 es justo el mínimo para inyectar gestos sin root. |
| Credenciales en el equipo | DPAPI (`CryptProtectData`, disponible en Windows 7) y Android Keystore (API 23+) | Protegen el token de instalación del registro central. |
| Servidor | **Node.js + PostgreSQL** en la VPS: el registro actual más la señalización y el relay de TCP | Reutiliza la etapa 01. Si las mediciones de CPU lo justifican, el relay se reescribe en Go o Rust. En el servidor no rige la restricción de Windows 7. |
| Instalador de Windows | MSI con WiX, firmado con Authenticode SHA-256 | MSI es nativo en Windows 7. Para la firma SHA-256, Windows 7 necesita KB4474419 y KB4490628. |

**Costo de la alternativa:** son dos interfaces (WPF y Compose) sobre un solo motor. Una interfaz única exigiría Qt 5.15 sin parches o un motor web obsoleto, y ambas opciones son peores para un producto de acceso remoto.

## 3. Riesgos y cómo se controlan

- **Seguridad de memoria en C++.** Superficie de parseo mínima (nanopb), compilación con AddressSanitizer/UBSan en las pruebas, fuzzing de los mensajes de red, warnings como errores y auditoría de dependencias.
- **Windows 7 sin parches del sistema.** El instalador comprueba SP1 y los KB requeridos. Toda la criptografía va dentro del producto, sin depender del sistema.
- **.NET Framework 4.8 en Windows 7.** No viene preinstalado. El instalador lo detecta y ofrece el paquete oficial de Microsoft.
- **Equipos de 32 bits.** Se compila x86 para Windows y armeabi-v7a para Android desde el primer build.
- **Rendimiento con GDI en Windows 7.** Usar captura por regiones modificadas y FPS adaptativos. Se mide en una VM o PC real con Windows 7.

## 4. Primer hito técnico (etapa 05 adelantada como prueba de concepto)

1. Núcleo C++ mínimo: conexión TLS a la VPS de pruebas, autenticación con el registro central y sesión con aceptación explícita del receptor.
2. Windows 7 → Windows 10 **solo ver**: captura GDI, VP8 y relay TCP. Cerrar desde cualquiera de los dos extremos corta la transmisión.
3. Medir CPU, ancho de banda y latencia en un Windows 7 real o virtual de 32 y 64 bits.
4. Repetir con Android 7 como receptor (MediaProjection) para validar el núcleo por JNI.

Cada parte se prueba en un entorno aislado, sin tocar producción. Al aprobarse, se actualiza la columna Actual de PLAN-INTEGRACION.md.

## 5. Herramientas necesarias en la PC de desarrollo

Comprobado en esta PC el 2026-12-26:

- **Instalados:** Git 2.56, Node 26 y Python 3.15.
- **Faltan:** Visual Studio 2022 o sus Build Tools (C++ de escritorio y .NET Framework 4.8 developer pack), CMake, y Android Studio con NDK y SDK.
- **Para las pruebas reales:** una **VM de Windows 7 SP1** (32 y 64 bits) y un **teléfono o emulador con Android 7**.
