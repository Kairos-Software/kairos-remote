// Escalado dinámico de la resolución de video (entrada 046). Si la red no da para la resolución
// completa, el equipo asistido achica la imagen antes de codificar: un 75 % o un 50 % bien
// comprimido se ve mejor que la imagen completa con bloques. El técnico la vuelve a agrandar.
#pragma once

#include <algorithm>
#include <cstdint>
#include <vector>

namespace escala {

// Niveles: 0 = 100 %, 1 = 75 %, 2 = 50 %.
constexpr unsigned kNiveles = 3;
constexpr unsigned kNumerador[kNiveles] = {4, 3, 2};  // sobre 4

// Tamaño codificado para un nivel: par (VP8 trabaja con 4:2:0) y nunca menor que 64 px.
inline void medida(uint32_t w, uint32_t h, unsigned nivel, uint32_t& ow, uint32_t& oh) {
    if (nivel >= kNiveles) nivel = kNiveles - 1;
    ow = std::max<uint32_t>(64, (w * kNumerador[nivel] / 4) & ~1u);
    oh = std::max<uint32_t>(64, (h * kNumerador[nivel] / 4) & ~1u);
    if (ow > w) ow = w & ~1u;
    if (oh > h) oh = h & ~1u;
}

// Achica BGRA por promedio de área (cada píxel de salida promedia el rectángulo que cubre en la
// entrada): sin bloques ni texto serruchado. Separable y en punto fijo: primero cada fila a lo
// ancho, después las columnas a lo alto, con pesos calculados una sola vez. stride en bytes.
// false si los argumentos no tienen sentido.
struct Tap { uint32_t first, count; uint32_t weight[4]; };  // pesos que suman 4096: todo entra en 32 bits

inline bool taps(uint32_t src, uint32_t dst, std::vector<Tap>& out) {
    out.assign(dst, Tap{});
    for (uint32_t i = 0; i < dst; ++i) {
        const uint64_t a = static_cast<uint64_t>(i) * src * 65536 / dst;      // en 1/65536 de píxel
        const uint64_t b = static_cast<uint64_t>(i + 1) * src * 65536 / dst;
        Tap& t = out[i];
        t.first = static_cast<uint32_t>(a >> 16);
        uint32_t sum = 0;
        for (uint64_t p = t.first; p < src && (p << 16) < b; ++p) {
            if (t.count == 4) return false;  // solo hasta reducir a la mitad o menos de 1:4
            const uint64_t c = std::max(a, p << 16), d = std::min(b, (p + 1) << 16);
            t.weight[t.count] = static_cast<uint32_t>((d - c) * 4096 / (b - a));
            sum += t.weight[t.count++];
        }
        if (!t.count) return false;
        t.weight[0] += 4096 - sum;  // redondeo: que sumen exacto
    }
    return true;
}

inline bool achicar(const uint8_t* src, uint32_t w, uint32_t h, uint32_t stride, uint32_t ow, uint32_t oh,
                    std::vector<uint8_t>& out) {
    if (!src || !w || !h || !ow || !oh || ow > w || oh > h || stride < w * 4 || w > 4 * ow || h > 4 * oh) return false;
    std::vector<Tap> tx, ty;
    if (!taps(w, ow, tx) || !taps(h, oh, ty)) return false;
    // Pasada horizontal: h filas de ow píxeles, en 16 bits por canal (valor * 256).
    std::vector<uint16_t> mid(static_cast<size_t>(ow) * h * 4);
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* line = src + static_cast<size_t>(y) * stride;
        uint16_t* m = mid.data() + static_cast<size_t>(y) * ow * 4;
        for (uint32_t x = 0; x < ow; ++x) {
            const Tap& t = tx[x];
            uint32_t acc[4] = {0, 0, 0, 0};
            for (uint32_t k = 0; k < t.count; ++k) {
                const uint8_t* p = line + static_cast<size_t>(t.first + k) * 4;
                for (int c = 0; c < 4; ++c) acc[c] += p[c] * t.weight[k];
            }
            for (int c = 0; c < 4; ++c) m[x * 4 + c] = static_cast<uint16_t>((acc[c] + 8) >> 4);  // valor * 256
        }
    }
    // Pasada vertical.
    out.resize(static_cast<size_t>(ow) * oh * 4);
    const size_t row = static_cast<size_t>(ow) * 4;
    for (uint32_t y = 0; y < oh; ++y) {
        const Tap& t = ty[y];
        uint8_t* o = out.data() + y * row;
        for (size_t i = 0; i < row; ++i) {
            uint32_t acc = 0;  // como mucho 65280 * 4096
            for (uint32_t k = 0; k < t.count; ++k) acc += mid[(t.first + k) * row + i] * t.weight[k];
            o[i] = static_cast<uint8_t>((acc + (1u << 19)) >> 20);
        }
    }
    return true;
}

// Elige el nivel con histéresis a partir de la tasa que el ajuste dinámico pudo sostener y la
// elegida en Ajustes, para la resolución completa. Baja enseguida cuando la red no alcanza y sube
// recién tras unos segundos estables, para no ir y venir.
struct Selector {
    unsigned nivel = 0;
    uint32_t estables = 0;  // segundos seguidos en que alcanzaría para el nivel de arriba

    // Llamar una vez por segundo. Devuelve true si cambió el nivel.
    bool actualizar(uint32_t kbpsActual, uint32_t kbpsElegido, uint32_t w, uint32_t h) {
        // Alrededor de 0,07 bits por píxel y cuadro a 30 FPS es el mínimo para texto legible en
        // VP8 de pantalla: 1920x1080 necesita ~4,3 Mb/s; 1440x810 ~2,5; 960x540 ~1,1.
        auto necesaria = [&](unsigned n) {
            uint32_t ow, oh;
            medida(w, h, n, ow, oh);
            return static_cast<uint32_t>(static_cast<uint64_t>(ow) * oh * 30 * 7 / 100 / 1000);
        };
        const uint32_t disponible = std::min(kbpsActual, kbpsElegido);
        unsigned objetivo = 0;
        while (objetivo + 1 < kNiveles && disponible < necesaria(objetivo)) ++objetivo;
        if (objetivo > nivel) {  // empeoró: bajar ya
            nivel = objetivo;
            estables = 0;
            return true;
        }
        if (objetivo < nivel) {  // mejoró: subir de a un nivel tras 5 s estables
            if (++estables >= 5) {
                --nivel;
                estables = 0;
                return true;
            }
            return false;
        }
        estables = 0;
        return false;
    }
};

}  // namespace escala
