// Pruebas del núcleo sin dependencias externas. Ejecutar con ctest.
#include "kairos/kairos.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <cstdio>
#include <cstring>

static int failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FALLA %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                   \
        }                                                                 \
    } while (0)

static void test_version() {
    CHECK(std::strcmp(kr_version(), KAIROS_VERSION) == 0);
}

static void test_roundtrip() {
    uint8_t buf[KR_FRAME_HEADER_SIZE];
    const uint32_t lengths[] = {0u, 1u, 255u, 65536u, KR_MAX_PAYLOAD};
    for (uint32_t n : lengths) {
        for (uint8_t t = 1; t <= KR_FRAME_TYPE_MAX; ++t) {
            kr_frame_header in{t, n};
            CHECK(kr_frame_encode_header(&in, buf, sizeof buf) == KR_OK);
            kr_frame_header out{0, 0};
            CHECK(kr_frame_decode_header(buf, sizeof buf, &out) == KR_OK);
            CHECK(out.type == t && out.payload_length == n);
        }
    }
}

static void test_encode_rejects() {
    uint8_t buf[KR_FRAME_HEADER_SIZE];
    kr_frame_header bad_type{0, 1};
    CHECK(kr_frame_encode_header(&bad_type, buf, sizeof buf) == KR_ERR_TYPE);
    kr_frame_header big{KR_FRAME_VIDEO, KR_MAX_PAYLOAD + 1};
    CHECK(kr_frame_encode_header(&big, buf, sizeof buf) == KR_ERR_TOO_LARGE);
    kr_frame_header ok{KR_FRAME_HELLO, 0};
    CHECK(kr_frame_encode_header(&ok, buf, KR_FRAME_HEADER_SIZE - 1) == KR_ERR_BUFFER);
    CHECK(kr_frame_encode_header(nullptr, buf, sizeof buf) == KR_ERR_ARGUMENT);
}

static void test_decode_rejects() {
    kr_frame_header h{0, 0};
    const uint8_t good[] = {'K', 'R', 1, KR_FRAME_VIDEO, 0, 0, 1, 0};

    // Parcial válido: pide más bytes y no modifica la salida.
    for (size_t n = 0; n < sizeof good; ++n) {
        h = {99, 99};
        CHECK(kr_frame_decode_header(good, n, &h) == KR_NEED_MORE);
        CHECK(h.type == 99 && h.payload_length == 99);
    }
    const uint8_t magic[] = {'X'};
    CHECK(kr_frame_decode_header(magic, 1, &h) == KR_ERR_MAGIC);
    const uint8_t version[] = {'K', 'R', 2};
    CHECK(kr_frame_decode_header(version, 3, &h) == KR_ERR_VERSION);
    const uint8_t type0[] = {'K', 'R', 1, 0};
    CHECK(kr_frame_decode_header(type0, 4, &h) == KR_ERR_TYPE);
    const uint8_t type_hi[] = {'K', 'R', 1, KR_FRAME_TYPE_MAX + 1};
    CHECK(kr_frame_decode_header(type_hi, 4, &h) == KR_ERR_TYPE);
    const uint8_t huge[] = {'K', 'R', 1, KR_FRAME_VIDEO, 0xFF, 0xFF, 0xFF, 0xFF};
    CHECK(kr_frame_decode_header(huge, sizeof huge, &h) == KR_ERR_TOO_LARGE);
    CHECK(kr_frame_decode_header(nullptr, 4, &h) == KR_ERR_ARGUMENT);
    CHECK(kr_frame_decode_header(good, sizeof good, nullptr) == KR_ERR_ARGUMENT);
}

// Todas las entradas posibles de 4 bytes iniciales con longitud fija: nunca falla de forma
// indefinida y solo acepta las combinaciones válidas.
static void test_decode_exhaustive_prefix() {
    uint8_t buf[KR_FRAME_HEADER_SIZE] = {0, 0, 0, 0, 0, 0, 0, 1};
    unsigned accepted = 0;
    for (unsigned v = 0; v < (1u << 16); ++v) {
        buf[2] = static_cast<uint8_t>(v >> 8);
        buf[3] = static_cast<uint8_t>(v);
        for (unsigned m = 0; m < 2; ++m) {
            buf[0] = m ? 'K' : 'k';
            buf[1] = 'R';
            kr_frame_header h{0, 0};
            if (kr_frame_decode_header(buf, sizeof buf, &h) == KR_OK) ++accepted;
        }
    }
    CHECK(accepted == static_cast<unsigned>(KR_FRAME_TYPE_MAX));
}

static void test_capture() {
#ifdef _WIN32
    CHECK(kr_capturer_open(nullptr) == KR_ERR_ARGUMENT);
    kr_image none{};
    CHECK(kr_capturer_frame(nullptr, &none) == KR_ERR_ARGUMENT);
    // Con la sesión bloqueada o un aviso de UAC activo, el escritorio visible es el seguro
    // (Winlogon) y un proceso común no puede capturarlo: la prueba se omite y lo informa.
    HDESK input = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
    if (input == nullptr) {
        std::printf("captura GDI: OMITIDA (escritorio bloqueado o seguro; desbloquear la PC y repetir)\n");
        return;
    }
    CloseDesktop(input);
    kr_capturer* c = nullptr;
    CHECK(kr_capturer_open(&c) == KR_OK);
    if (c == nullptr) return;
    kr_image img{};
    // En una sesión de escritorio remoto con la ventana del cliente minimizada no hay
    // superficie que copiar y BitBlt falla: también se omite y se informa.
    if (kr_capturer_frame(c, &img) != KR_OK && GetSystemMetrics(SM_REMOTESESSION) != 0) {
        std::printf("captura GDI: OMITIDA (sesión remota sin pantalla visible; restaurar la ventana y repetir)\n");
        kr_capturer_close(c);
        return;
    }
    for (int i = 0; i < 3; ++i) CHECK(kr_capturer_frame(c, &img) == KR_OK);
    CHECK(img.pixels != nullptr && img.width > 0 && img.height > 0 && img.stride == img.width * 4u);
    std::printf("captura GDI: %ux%u\n", img.width, img.height);
    kr_capturer_close(c);
    CHECK(kr_capturer_open(nullptr) == KR_ERR_ARGUMENT);
    CHECK(kr_capturer_frame(nullptr, &img) == KR_ERR_ARGUMENT);
#endif
}

int main() {
#ifdef _WIN32
    SetProcessDPIAware();  // disponible desde Vista: resolución real en la captura
#endif
    test_version();
    test_roundtrip();
    test_encode_rejects();
    test_decode_rejects();
    test_decode_exhaustive_prefix();
    test_capture();
    if (failures == 0) std::printf("OK: todas las pruebas del nucleo\n");
    return failures == 0 ? 0 : 1;
}
