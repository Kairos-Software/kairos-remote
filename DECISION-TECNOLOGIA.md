# Kairos Remote · Decisión de tecnología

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
