// Entrada 048: achicar la imagen del visor rápido y suave.
//
// StretchDIBits con HALFTONE costaba ~29 ms por cuadro a 1728x972 (medido en Windows 10): el visor no
// llegaba a 30 FPS, el acuse de cada cuadro salía tarde y el equipo asistido bajaba la calidad creyendo
// que la red no daba abasto. Esto es bilineal separable en 8 bits con SSE2 (y sin SSE2, lo mismo en C):
// ~3-5 ms. Para reducir a menos de ~0,6 primero se promedia de a 2x2, así el texto no se serrucha.
#pragma once

#include <windows.h>
#include <emmintrin.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace reescalar {

struct Eje {
    std::vector<uint32_t> a, b;   // índices de las dos muestras
    std::vector<uint16_t> peso;   // peso de b en 1/256 (0..256)
};

inline void preparar(uint32_t origen, uint32_t destino, Eje& e) {
    e.a.resize(destino);
    e.b.resize(destino);
    e.peso.resize(destino);
    const int64_t maximo = static_cast<int64_t>(origen - 1) * 256;
    for (uint32_t i = 0; i < destino; ++i) {
        // Centro del píxel de destino en el origen, en 1/256 de píxel: (i + 0,5) * origen / destino - 0,5.
        int64_t p = (2 * static_cast<int64_t>(i) + 1) * origen * 256 / (2 * static_cast<int64_t>(destino)) - 128;
        p = std::clamp<int64_t>(p, 0, maximo);
        e.a[i] = static_cast<uint32_t>(p >> 8);
        e.b[i] = std::min(e.a[i] + 1, origen - 1);
        e.peso[i] = static_cast<uint16_t>(p & 255);
    }
}

inline bool sse2() {
#if defined(_M_X64) || defined(__x86_64__)
    return true;
#else
    static const bool hay = IsProcessorFeaturePresent(PF_XMMI64_INSTRUCTIONS_AVAILABLE) != FALSE;
    return hay;
#endif
}

// Promedio 2x2: w x h -> (w/2) x (h/2).
inline void mitad(const uint8_t* src, uint32_t w, uint32_t h, size_t stride, std::vector<uint8_t>& out) {
    const uint32_t ow = w / 2, oh = h / 2;
    out.resize(static_cast<size_t>(ow) * oh * 4);
    for (uint32_t y = 0; y < oh; ++y) {
        const uint8_t* r0 = src + static_cast<size_t>(2 * y) * stride;
        const uint8_t* r1 = r0 + stride;
        uint8_t* o = out.data() + static_cast<size_t>(y) * ow * 4;
        for (uint32_t x = 0; x < ow; ++x)
            for (int c = 0; c < 4; ++c)
                o[x * 4 + c] = static_cast<uint8_t>((r0[x * 8 + c] + r0[x * 8 + 4 + c] + r1[x * 8 + c] +
                                                     r1[x * 8 + 4 + c] + 2) >> 2);
    }
}

class Escalador {
public:
    // BGRA (4 bytes por píxel). destino: ancho * 4 bytes por fila, contiguo. false si los datos no sirven.
    bool achicar(const uint8_t* src, uint32_t w, uint32_t h, size_t stride, uint32_t dw, uint32_t dh, uint8_t* dst,
                 bool forzarC = false) {
        if (!src || !dst || !w || !h || !dw || !dh || dw > w || dh > h || stride < static_cast<size_t>(w) * 4) return false;
        // Reducir de a mitades mientras quede por debajo de ~0,6.
        const uint8_t* fuente = src;
        size_t paso = stride;
        int usado = 0;
        while ((w >= 2 * dw - dw / 4 || h >= 2 * dh - dh / 4) && w / 2 >= dw && h / 2 >= dh) {
            mitad(fuente, w, h, paso, mitades_[usado]);
            fuente = mitades_[usado].data();
            w /= 2;
            h /= 2;
            paso = static_cast<size_t>(w) * 4;
            usado ^= 1;
        }
        if (w != w_ || dw != dw_) { preparar(w, dw, x_); prepararPesos(); w_ = w; dw_ = dw; }
        if (h != h_ || dh != dh_) { preparar(h, dh, y_); h_ = h; dh_ = dh; }
        fila_.resize(static_cast<size_t>(w) * 4 + 16);
        const bool rapido = !forzarC && sse2();
        for (uint32_t y = 0; y < dh; ++y) {
            vertical(fuente + static_cast<size_t>(y_.a[y]) * paso, fuente + static_cast<size_t>(y_.b[y]) * paso,
                     y_.peso[y], static_cast<size_t>(w) * 4, rapido);
            horizontal(dst + static_cast<size_t>(y) * dw * 4, dw, rapido);
        }
        return true;
    }

private:
    void prepararPesos() {
        pesos_.resize(x_.peso.size() * 8);
        for (size_t i = 0; i < x_.peso.size(); ++i)
            for (int k = 0; k < 8; ++k)
                pesos_[i * 8 + k] = static_cast<uint16_t>(k < 4 ? 256 - x_.peso[i] : x_.peso[i]);
    }

    void vertical(const uint8_t* r0, const uint8_t* r1, uint16_t peso, size_t n, bool rapido) {
        uint8_t* o = fila_.data();
        const uint16_t p0 = static_cast<uint16_t>(256 - peso), p1 = peso;
        size_t i = 0;
        if (rapido) {
            const __m128i cero = _mm_setzero_si128(), w0 = _mm_set1_epi16(static_cast<short>(p0)),
                          w1 = _mm_set1_epi16(static_cast<short>(p1)), medio = _mm_set1_epi16(128);
            for (; i + 16 <= n; i += 16) {
                const __m128i a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(r0 + i));
                const __m128i b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(r1 + i));
                // a * p0 + b * p1 <= 255 * 256: entra en 16 bits sin signo.
                __m128i lo = _mm_add_epi16(_mm_mullo_epi16(_mm_unpacklo_epi8(a, cero), w0),
                                           _mm_mullo_epi16(_mm_unpacklo_epi8(b, cero), w1));
                __m128i hi = _mm_add_epi16(_mm_mullo_epi16(_mm_unpackhi_epi8(a, cero), w0),
                                           _mm_mullo_epi16(_mm_unpackhi_epi8(b, cero), w1));
                lo = _mm_srli_epi16(_mm_add_epi16(lo, medio), 8);
                hi = _mm_srli_epi16(_mm_add_epi16(hi, medio), 8);
                _mm_storeu_si128(reinterpret_cast<__m128i*>(o + i), _mm_packus_epi16(lo, hi));
            }
        }
        for (; i < n; ++i) o[i] = static_cast<uint8_t>((r0[i] * p0 + r1[i] * p1 + 128) >> 8);
    }

    void horizontal(uint8_t* out, uint32_t dw, bool rapido) {
        const uint8_t* f = fila_.data();
        if (rapido) {
            const __m128i cero = _mm_setzero_si128(), medio = _mm_set1_epi16(128);
            for (uint32_t x = 0; x < dw; ++x) {
                int a, b;
                std::memcpy(&a, f + static_cast<size_t>(x_.a[x]) * 4, 4);
                std::memcpy(&b, f + static_cast<size_t>(x_.b[x]) * 4, 4);
                const __m128i par = _mm_unpacklo_epi8(_mm_unpacklo_epi32(_mm_cvtsi32_si128(a), _mm_cvtsi32_si128(b)), cero);
                const __m128i w = _mm_loadu_si128(reinterpret_cast<const __m128i*>(pesos_.data() + static_cast<size_t>(x) * 8));
                __m128i m = _mm_mullo_epi16(par, w);
                m = _mm_add_epi16(m, _mm_srli_si128(m, 8));
                m = _mm_srli_epi16(_mm_add_epi16(m, medio), 8);
                const int v = _mm_cvtsi128_si32(_mm_packus_epi16(m, cero));
                std::memcpy(out + static_cast<size_t>(x) * 4, &v, 4);
            }
            return;
        }
        for (uint32_t x = 0; x < dw; ++x) {
            const uint8_t* a = f + static_cast<size_t>(x_.a[x]) * 4;
            const uint8_t* b = f + static_cast<size_t>(x_.b[x]) * 4;
            const uint32_t p1 = x_.peso[x], p0 = 256 - p1;
            for (int c = 0; c < 4; ++c) out[x * 4 + c] = static_cast<uint8_t>((a[c] * p0 + b[c] * p1 + 128) >> 8);
        }
    }

    Eje x_, y_;
    uint32_t w_ = 0, dw_ = 0, h_ = 0, dh_ = 0;
    std::vector<uint16_t> pesos_;
    std::vector<uint8_t> fila_, mitades_[2];
};

}  // namespace reescalar
