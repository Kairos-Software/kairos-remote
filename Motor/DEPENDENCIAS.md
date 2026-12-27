# Dependencias del motor · procedencia, versión y licencia

Solo bibliotecas de propósito general mantenidas por sus autores (decisión 013). Ninguna proviene del ejemplo KAIROS SOPORTE. Las fuentes se descargan de los repositorios oficiales con el hash fijado en `CMakeLists.txt`. Si el hash no coincide, CMake detiene la compilación.

| Biblioteca | Versión | Estado | Origen oficial | SHA-256 del archivo | Licencia |
|---|---|---|---|---|---|
| Mbed TLS (incluye TF-PSA-Crypto) | 4.1.2, rama LTS con soporte hasta marzo de 2029 según BRANCHES.md | **Integrada** | github.com/Mbed-TLS/mbedtls, release `mbedtls-4.1.2`, archivo `mbedtls-4.1.2.tar.bz2` | `392215e5e4846df04e2f4c4516079303bd73edde837d8f3e68fb4d4d7ddf0126`, igual al publicado en `mbedtls-4.1.2-sha256sum.txt` | Apache-2.0 o GPL-2.0-or-later. Se usa **Apache-2.0** |
| libvpx (VP8) | 1.17.0 | **Integrada** (solo VP8, tiempo real, `Herramientas/compilar-libvpx.sh`) | github.com/webmproject/libvpx, etiqueta `v1.17.0` (objeto 82615ff0733cd4063838c352bc2e2ab225f37ade) | `1020f184046187baa2985dbde38e0691f49c44088bca7a1842b0236c6081dc0a` (calculado: el proyecto no publica hash del archivo) | BSD-3-Clause más concesión de patentes (PATENTS) |
| nanopb | 0.4.9.3 | **Integrada** (biblioteca de ejecución y generador) | github.com/nanopb/nanopb, release `nanopb-0.4.9.3`, archivo `nanopb-0.4.9.3.tar.gz` | `3dcfe9e47b7ae5f5e567ca8df7a5d1c8e43996898ad20c7ef9f61c4054b2d250`, igual al indicado por GitHub | zlib |

Todos los archivos se descargaron el 2026-12-26.

## Certificados raíz incluidos en la app (Windows/src/raices_panel.h)

Son certificados públicos, no secretos. La app confía solo en ellos para conectarse con el panel (entrada 022).

| Certificado | Origen oficial | SHA-256 del certificado (verificado con el publicado en letsencrypt.org/certificates) | Vence |
|---|---|---|---|
| ISRG Root X1 (RSA 4096) | https://letsencrypt.org/certs/isrgrootx1.pem | `96:BC:EC:06:26:49:76:F3:74:60:77:9A:CF:28:C5:A7:CF:E8:A3:C0:AA:E1:1A:8F:FC:EE:05:C0:BD:DF:08:C6` | 2035-06-04 |
| ISRG Root X2 (ECDSA P-384) | https://letsencrypt.org/certs/isrg-root-x2.pem | `69:72:9B:8E:15:A8:6E:FC:17:7A:57:AF:B7:17:1D:FC:64:AD:D2:8C:2F:CA:8C:F1:50:7E:34:45:3C:CB:14:70` | 2040-09-17 |

Descargados el 2026-12-26. Si el panel cambia de autoridad certificadora, se agrega su raíz y se registra aquí.

## Uso en Windows 7

Mbed TLS se compila con el mínimo del preset (`0x0600` Vista o `0x0601` Windows 7) y CRT estático. Su fuente de entropía incluida usa `BCRYPT_USE_SYSTEM_PREFERRED_RNG`, que Vista no tiene. Por eso se activa `MBEDTLS_PSA_DRIVER_GET_ENTROPY` con la implementación propia `src/entropia_windows.c`, que usa `BCryptOpenAlgorithmProvider` y `BCryptGenRandom`. Del sistema importa además `inet_pton` (WS2_32.dll). Todas estas funciones existen desde Vista. Lo comprueba `Herramientas/verificar-windows.ps1`.

## Herramientas de compilación (no se distribuyen)

Instaladas el 2026-12-26 con autorización del propietario:

| Herramienta | Versión | Origen | Licencia | Uso |
|---|---|---|---|---|
| NASM | 3.02 | winget `NASM.NASM` (nasm.us) | BSD-2-Clause | Ensamblador de libvpx |
| GNU make (ezwinports) | 4.4.1 | winget `ezwinports.make` | GPL-3.0 | `configure` de libvpx |
| protobuf (Python) | 7.37.0 (2026-12-09) | PyPI | BSD-3-Clause | Generador de nanopb |
| grpcio-tools / grpcio (Python) | 1.86.0 (2026-11-30) | PyPI | Apache-2.0 | `protoc` del generador de nanopb |

- Los paquetes de Python viven en `%LOCALAPPDATA%\KairosRemote\herramientas\nanopb-venv` (Python 3.13). Se eligieron versiones con más de dos semanas de publicación, en lugar de las más nuevas, que tenían 8 y 12 días.
- **libvpx** se compila en `%LOCALAPPDATA%\KairosRemote\obra`, porque sus makefiles no admiten espacios en las rutas. El make nativo de Windows truncaba a 8191 caracteres la lista de fuentes que pasa al generador de proyectos (faltaban vpx_dsp, vpx_mem, vpx_scale y el ensamblador). El script obtiene ese comando con `make -n` y lo ejecuta con bash. Después controla que estén las fuentes clave.
- El resultado queda en `Motor/build/deps/libvpx/<arq>`, fuera de Git. Para reconstruirlo: `bash Herramientas/compilar-libvpx.sh x64` y `... x86`.

## Material de prueba

`tests/ca_prueba.h` contiene dos autoridades de prueba (EC y RSA con intermedio), sus hojas para `pruebas.kairos.invalid` (una vencida) y sus claves privadas, generadas con OpenSSL el 2026-12-26. Mismas reglas que el archivo siguiente.

`tests/claves_prueba.h` contiene dos certificados autofirmados con sus claves privadas, generados con OpenSSL el 2026-12-26 para el nombre inexistente `pruebas.kairos.invalid`. Solo sirven para las pruebas, no protegen nada y nunca deben usarse en un servicio.

## Avisos para la distribución

Al distribuir binarios hay que incluir los textos de licencia de cada biblioteca: LICENSE de Mbed TLS (Apache-2.0), LICENSE y PATENTS de libvpx, y LICENSE.txt de nanopb. Esto queda para el instalador (etapa 08).

## Android 026
El APK incorpora kotlin-stdlib 2.2.10 (Apache 2.0) del compilador oficial, hash del ZIP en HERRAMIENTAS.md. No incorpora todavía el motor C++ por JNI.
