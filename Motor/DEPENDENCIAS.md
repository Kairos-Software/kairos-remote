# Dependencias del motor · procedencia, versión y licencia

Solo bibliotecas de propósito general mantenidas por sus autores (decisión 013). Ninguna proviene del ejemplo KAIROS SOPORTE. Las fuentes se descargan de los repositorios oficiales con el hash fijado en `CMakeLists.txt`. Si el hash no coincide, CMake detiene la compilación.

| Biblioteca | Versión | Estado | Origen oficial | SHA-256 del archivo | Licencia |
|---|---|---|---|---|---|
| Mbed TLS (incluye TF-PSA-Crypto) | 4.1.2, rama LTS con soporte hasta marzo de 2029 según BRANCHES.md | **Integrada** | github.com/Mbed-TLS/mbedtls, release `mbedtls-4.1.2`, archivo `mbedtls-4.1.2.tar.bz2` | `392215e5e4846df04e2f4c4516079303bd73edde837d8f3e68fb4d4d7ddf0126`, igual al publicado en `mbedtls-4.1.2-sha256sum.txt` | Apache-2.0 o GPL-2.0-or-later. Se usa **Apache-2.0** |
| libvpx (VP8) | 1.17.0 | Descargada y verificada, sin integrar | github.com/webmproject/libvpx, etiqueta `v1.17.0` (objeto 82615ff0733cd4063838c352bc2e2ab225f37ade) | `1020f184046187baa2985dbde38e0691f49c44088bca7a1842b0236c6081dc0a` (calculado: el proyecto no publica hash del archivo) | BSD-3-Clause más concesión de patentes (PATENTS) |
| nanopb | 0.4.9.3 | Descargada y verificada, sin integrar | github.com/nanopb/nanopb, release `nanopb-0.4.9.3`, archivo `nanopb-0.4.9.3.tar.gz` | `3dcfe9e47b7ae5f5e567ca8df7a5d1c8e43996898ad20c7ef9f61c4054b2d250`, igual al indicado por GitHub | zlib |

Todos los archivos se descargaron el 2026-12-26.

## Uso en Windows 7

Mbed TLS se compila con `_WIN32_WINNT=0x0601` y CRT estático. Del sistema solo importa `BCryptGenRandom` (bcrypt.dll) e `inet_pton` (WS2_32.dll), ambas disponibles desde Windows Vista. Lo comprueba `Herramientas/verificar-win7.ps1`.

## Requisitos pendientes para integrar el resto

- **libvpx:** se compila con su script `configure` (target `x86-win32-vs17` / `x86_64-win64-vs17`), que necesita `make` y un ensamblador (`nasm` o `yasm`). Ninguno está instalado en esta PC.
- **nanopb:** el generador de código necesita Python con los paquetes `protobuf` y `grpcio-tools`, que se instalan desde PyPI. La biblioteca de ejecución es C puro y se integra con CMake.

## Material de prueba

`tests/claves_prueba.h` contiene dos certificados autofirmados con sus claves privadas, generados con OpenSSL el 2026-12-26 para el nombre inexistente `pruebas.kairos.invalid`. Solo sirven para las pruebas, no protegen nada y nunca deben usarse en un servicio.

## Avisos para la distribución

Al distribuir binarios hay que incluir los textos de licencia de cada biblioteca: LICENSE de Mbed TLS (Apache-2.0), LICENSE y PATENTS de libvpx, y LICENSE.txt de nanopb. Esto queda para el instalador (etapa 08).
