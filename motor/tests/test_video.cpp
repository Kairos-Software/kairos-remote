// Pruebas de VP8: ida y vuelta, fotogramas clave, tamaños impares, datos corruptos y
// medición de rendimiento con la pantalla real.
#include "kairos/kairos.h"

#ifdef _WIN32
#include <windows.h>
#endif

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

static int failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FALLA %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                   \
        }                                                                 \
    } while (0)

namespace {

struct Picture {
    uint32_t w, h;
    std::vector<uint8_t> px;
    kr_image view() const { return kr_image{px.data(), w, h, w * 4u}; }
};

// Degradado con un cuadrado que se desplaza: contenido parecido a una pantalla.
Picture make_picture(uint32_t w, uint32_t h, uint32_t frame) {
    Picture p{w, h, std::vector<uint8_t>(static_cast<size_t>(w) * h * 4)};
    for (uint32_t y = 0; y < h; ++y) {
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t* o = &p.px[(static_cast<size_t>(y) * w + x) * 4];
            const bool square = x >= frame * 2 && x < frame * 2 + 40 && y >= 30 && y < 70;
            o[0] = square ? 30 : static_cast<uint8_t>(x * 255 / w);
            o[1] = square ? 200 : static_cast<uint8_t>(y * 255 / h);
            o[2] = square ? 240 : 120;
            o[3] = 255;
        }
    }
    return p;
}

double mean_abs_error(const Picture& a, const kr_image& b) {
    double sum = 0;
    for (uint32_t y = 0; y < a.h; ++y)
        for (uint32_t x = 0; x < a.w; ++x)
            for (int c = 0; c < 3; ++c)
                sum += std::abs(a.px[(static_cast<size_t>(y) * a.w + x) * 4 + c] -
                                b.pixels[static_cast<size_t>(y) * b.stride + x * 4 + c]);
    return sum / (static_cast<double>(a.w) * a.h * 3);
}

void roundtrip(uint32_t w, uint32_t h) {
    kr_encoder* enc = nullptr;
    kr_decoder* dec = nullptr;
    CHECK(kr_encoder_open(w, h, 30, 1500, &enc) == KR_OK);
    CHECK(kr_decoder_open(&dec) == KR_OK);
    if (enc == nullptr || dec == nullptr) return;

    double last_error = 1e9;
    int keyframes = 0;
    for (uint32_t f = 0; f < 30; ++f) {
        const Picture pic = make_picture(w, h, f);
        const kr_image img = pic.view();
        kr_packet pkt{};
        if (f == 10) CHECK(kr_encoder_set_bitrate(enc, 600) == KR_OK);   // entrada 041: en vivo
        if (f == 20) CHECK(kr_encoder_set_bitrate(enc, 1500) == KR_OK);
        CHECK(kr_encoder_encode(enc, &img, f == 15, &pkt) == KR_OK);
        CHECK(pkt.size > 0 && pkt.data != nullptr);
        if (f == 0 || f == 15) CHECK(pkt.keyframe == 1);
        keyframes += pkt.keyframe;
        kr_image out{};
        CHECK(kr_decoder_decode(dec, pkt.data, pkt.size, &out) == KR_OK);
        CHECK(out.width == w && out.height == h && out.pixels != nullptr);
        if (out.pixels != nullptr && out.width == w && out.height == h) last_error = mean_abs_error(pic, out);
    }
    CHECK(keyframes == 2);  // cambiar la tasa no fuerza fotogramas clave
    CHECK(kr_encoder_set_bitrate(enc, 49) == KR_ERR_ARGUMENT);
    CHECK(kr_encoder_set_bitrate(enc, 100001) == KR_ERR_ARGUMENT);
    CHECK(kr_encoder_set_bitrate(nullptr, 800) == KR_ERR_ARGUMENT);
    CHECK(last_error < 10.0);
    std::printf("VP8 %ux%u: error medio %.2f por canal, %d fotogramas clave\n", w, h, last_error, keyframes);
    kr_encoder_close(enc);
    kr_decoder_close(dec);
}

void test_rotation() {
    kr_decoder* dec = nullptr;
    CHECK(kr_decoder_open(&dec) == KR_OK);
    if (!dec) return;
    // Al girar el teléfono cambia el codificador, pero el visor conserva su decodificador.
    for (uint32_t w : {640u, 360u}) {
        const uint32_t h = w == 640 ? 360u : 640u;
        kr_encoder* enc = nullptr;
        CHECK(kr_encoder_open(w, h, 30, 1500, &enc) == KR_OK);
        if (!enc) break;
        const Picture pic = make_picture(w, h, 0);
        const kr_image img = pic.view();
        kr_packet pkt{};
        CHECK(kr_encoder_encode(enc, &img, 1, &pkt) == KR_OK && pkt.keyframe == 1);
        kr_image out{};
        CHECK(kr_decoder_decode(dec, pkt.data, pkt.size, &out) == KR_OK);
        CHECK(out.width == w && out.height == h && out.stride == w * 4 && out.pixels);
        if (out.pixels && out.width == w && out.height == h && out.stride == w * 4)
            CHECK(mean_abs_error(pic, out) < 10.0);
        kr_encoder_close(enc);
    }
    kr_decoder_close(dec);
}

void test_corrupt_input() {
    kr_decoder* dec = nullptr;
    CHECK(kr_decoder_open(&dec) == KR_OK);
    if (dec == nullptr) return;
    kr_image out{};
    std::srand(1234);
    int rejected = 0;
    for (int i = 0; i < 300; ++i) {
        std::vector<uint8_t> junk(1 + std::rand() % 2000);
        for (auto& b : junk) b = static_cast<uint8_t>(std::rand());
        if (kr_decoder_decode(dec, junk.data(), junk.size(), &out) != KR_OK) ++rejected;
    }
    CHECK(rejected > 0);  // basura sin cabecera VP8 válida: debe rechazarse sin fallar

    // Fotograma clave real truncado.
    kr_encoder* enc = nullptr;
    CHECK(kr_encoder_open(64, 64, 30, 300, &enc) == KR_OK);
    if (enc != nullptr) {
        const Picture pic = make_picture(64, 64, 0);
        const kr_image img = pic.view();
        kr_packet pkt{};
        CHECK(kr_encoder_encode(enc, &img, 1, &pkt) == KR_OK);
        kr_decoder* fresh = nullptr;
        CHECK(kr_decoder_open(&fresh) == KR_OK);
        if (fresh != nullptr && pkt.size > 10) CHECK(kr_decoder_decode(fresh, pkt.data, 10, &out) != KR_OK);
        kr_decoder_close(fresh);
        kr_encoder_close(enc);
    }
    std::printf("datos corruptos: %d de 300 rechazados, sin fallos\n", rejected);
    kr_decoder_close(dec);
}

void test_arguments() {
    kr_encoder* enc = nullptr;
    CHECK(kr_encoder_open(8, 8, 30, 1000, &enc) == KR_ERR_ARGUMENT);
    CHECK(kr_encoder_open(640, 480, 0, 1000, &enc) == KR_ERR_ARGUMENT);
    CHECK(kr_encoder_open(640, 480, 30, 1, &enc) == KR_ERR_ARGUMENT);
    CHECK(kr_encoder_open(640, 480, 30, 1000, nullptr) == KR_ERR_ARGUMENT);
    CHECK(kr_encoder_open(64, 64, 30, 300, &enc) == KR_OK);
    const Picture other = make_picture(32, 32, 0);
    const kr_image img = other.view();
    kr_packet pkt{};
    CHECK(kr_encoder_encode(enc, &img, 0, &pkt) == KR_ERR_ARGUMENT);  // tamaño distinto
    kr_encoder_close(enc);
    kr_decoder* dec = nullptr;
    CHECK(kr_decoder_open(&dec) == KR_OK);
    kr_image out{};
    CHECK(kr_decoder_decode(dec, nullptr, 10, &out) == KR_ERR_ARGUMENT);
    kr_decoder_close(dec);
    kr_encoder_close(nullptr);
    kr_decoder_close(nullptr);
}

// Informativo: costo de capturar y codificar la pantalla real de este equipo.
void measure_screen() {
#ifdef _WIN32
    kr_capturer* cap = nullptr;
    const kr_rect empty{0, 0, 0, 10}, outside{0, 0, INT32_MAX, INT32_MAX};
    CHECK(kr_capturer_open_rect(nullptr, &cap) == KR_ERR_ARGUMENT && !cap);
    CHECK(kr_capturer_open_rect(&outside, &cap) == KR_ERR_ARGUMENT && !cap);
    CHECK(kr_capturer_open_rect(&empty, &cap) == KR_ERR_ARGUMENT && !cap);
    CHECK(kr_capturer_draw_cursor(nullptr, 0) == KR_ERR_ARGUMENT);
    CHECK(kr_capturer_cursor(nullptr, nullptr) == KR_ERR_ARGUMENT);
    if (kr_capturer_open(&cap) != KR_OK) return;
    {  // entrada 041: el puntero se informa aparte y su forma está en la tabla
        kr_cursor_state cs{};
        CHECK(kr_capturer_cursor(cap, nullptr) == KR_ERR_ARGUMENT);
        CHECK(kr_capturer_cursor(cap, &cs) == KR_OK && cs.shape <= KR_CURSOR_SHAPE_MAX);
        CHECK(kr_capturer_draw_cursor(cap, 0) == KR_OK && kr_capturer_draw_cursor(cap, 1) == KR_OK);
    }
    kr_image img{};
    if (kr_capturer_frame(cap, &img) != KR_OK) {
        kr_capturer_close(cap);
        return;
    }
    CHECK(img.width == static_cast<uint32_t>(GetSystemMetrics(SM_CXSCREEN)) &&
          img.height == static_cast<uint32_t>(GetSystemMetrics(SM_CYSCREEN)));
    const kr_rect crop{10, 20, 74, 52};
    kr_capturer* region = nullptr;
    kr_image sub{};
    CHECK(kr_capturer_open_rect(&crop, &region) == KR_OK);
    CHECK(kr_capturer_frame(region, &sub) == KR_OK && sub.width == 64 && sub.height == 32);
    kr_capturer_close(region);
    std::printf("monitores: %d, recorte GDI %ux%u\n", GetSystemMetrics(SM_CMONITORS), sub.width, sub.height);
    kr_encoder* enc = nullptr;
    CHECK(kr_encoder_open(img.width, img.height, 15, 1500, &enc) == KR_OK);
    if (enc == nullptr) {
        kr_capturer_close(cap);
        return;
    }
    const int frames = 30;
    size_t bytes = 0, first = 0;
    double capture_ms = 0, encode_ms = 0;
    for (int i = 0; i < frames; ++i) {
        auto t0 = std::chrono::steady_clock::now();
        CHECK(kr_capturer_frame(cap, &img) == KR_OK);
        auto t1 = std::chrono::steady_clock::now();
        kr_packet pkt{};
        CHECK(kr_encoder_encode(enc, &img, 0, &pkt) == KR_OK);
        auto t2 = std::chrono::steady_clock::now();
        capture_ms += std::chrono::duration<double, std::milli>(t1 - t0).count();
        encode_ms += std::chrono::duration<double, std::milli>(t2 - t1).count();
        if (i == 0) first = pkt.size;
        else bytes += pkt.size;
    }
    std::printf("pantalla %ux%u: captura %.1f ms, codificacion %.1f ms por fotograma; "
                "clave %zu bytes, siguientes %.0f bytes de media\n",
                img.width, img.height, capture_ms / frames, encode_ms / frames, first,
                static_cast<double>(bytes) / (frames - 1));
    kr_encoder_close(enc);
    kr_capturer_close(cap);
#endif
}
// Entrada 048: texto fino a 1 Mb/s. Con la tasa normal queda borroso; el refinamiento con el cuantizador
// acotado (kr_encoder_set_quality) lo deja casi igual al original sin pasar por un fotograma clave.
void test_refinement_quality() {
    const uint32_t w = 1280, h = 720;
    Picture text{w, h, std::vector<uint8_t>(static_cast<size_t>(w) * h * 4)};
    for (uint32_t y = 0; y < h; ++y)
        for (uint32_t x = 0; x < w; ++x) {
            uint8_t* o = &text.px[(static_cast<size_t>(y) * w + x) * 4];
            // «Letras» de 1 px: trazos verticales y horizontales cortos en renglones de 18 px.
            const uint32_t fila = y % 18, col = x % 9;
            const bool tinta = fila >= 4 && fila < 14 && ((col == 1 || col == 6) || (fila == 4 && col < 7) ||
                                                        (fila == 9 && ((x / 9 + y / 18) % 3 == 0)));
            o[0] = o[1] = o[2] = tinta ? 20 : 245;
            o[3] = 255;
        }
    kr_encoder* enc = nullptr;
    kr_decoder* dec = nullptr;
    CHECK(kr_encoder_open(w, h, 60, 1000, &enc) == KR_OK);
    CHECK(kr_decoder_open(&dec) == KR_OK);
    if (!enc || !dec) return;
    double antes = 0, despues = 0;
    size_t tamano = 0;
    const kr_image view = text.view();
    for (int f = 0; f < 4; ++f) {
        if (f == 3) CHECK(kr_encoder_set_quality(enc, 10) == KR_OK);
        kr_packet pk{};
        CHECK(kr_encoder_encode(enc, &view, f == 0, &pk) == KR_OK && pk.size > 0);
        CHECK(f == 0 || !pk.keyframe);  // el refinamiento no es un fotograma clave
        kr_image out{};
        CHECK(kr_decoder_decode(dec, pk.data, pk.size, &out) == KR_OK);
        if (f == 2) antes = mean_abs_error(text, out);
        if (f == 3) { despues = mean_abs_error(text, out); tamano = pk.size; }
#ifdef _WIN32
        Sleep(90);
#endif
    }
    std::printf("refinamiento a 1 Mb/s, 1280x720 con texto: error medio %.2f -> %.2f (cuadro de %zu bytes)\n", antes,
                despues, tamano);
    CHECK(despues < antes / 3 && despues < 2.5);  // medido: 7,98 -> 2,02
    CHECK(kr_encoder_set_quality(enc, 0) == KR_OK);    // vuelve al normal
    CHECK(kr_encoder_set_quality(enc, 3) == KR_ERR_ARGUMENT);
    CHECK(kr_encoder_set_quality(enc, 64) == KR_ERR_ARGUMENT);
    CHECK(kr_encoder_set_quality(nullptr, 10) == KR_ERR_ARGUMENT);
    kr_decoder_close(dec);
    kr_encoder_close(enc);
}

}  // namespace

int main() {
#ifdef _WIN32
    SetProcessDPIAware();
#endif
    roundtrip(320, 240);
    roundtrip(161, 121);  // dimensiones impares
    test_rotation();
    test_corrupt_input();
    test_arguments();
    test_refinement_quality();
    measure_screen();
    if (failures == 0) std::printf("OK: todas las pruebas de video\n");
    return failures == 0 ? 0 : 1;
}
