// Codificación y decodificación VP8 en tiempo real (libvpx 1.17.0) con conversión de
// color propia BGRA <-> I420 (BT.601, rango limitado). La conversión es escalar; se
// optimizará cuando se mida en equipos con Windows 7.
#include "kairos/kairos.h"

#ifdef _MSC_VER
// vp8cx.h y vp8dx.h declaran funciones estáticas de control que no usamos. VS 2017 (v141_xp)
// no tiene /external: para silenciar encabezados de terceros, y C4505 se informa al final.
#pragma warning(disable : 4505)
#endif
#include <vpx/vp8cx.h>
#include <vpx/vp8dx.h>
#include <vpx/vpx_decoder.h>
#include <vpx/vpx_encoder.h>

#include <algorithm>
#include <new>
#include <thread>
#include <chrono>
#include <vector>

namespace {

inline uint8_t clamp255(int v) {
    return static_cast<uint8_t>(v < 0 ? 0 : (v > 255 ? 255 : v));
}

void bgra_to_i420(const kr_image& src, vpx_image_t& dst) {
    const uint32_t w = src.width, h = src.height;
    for (uint32_t y = 0; y < h; ++y) {
        const uint8_t* row = src.pixels + static_cast<size_t>(y) * src.stride;
        uint8_t* yrow = dst.planes[VPX_PLANE_Y] + static_cast<size_t>(y) * dst.stride[VPX_PLANE_Y];
        for (uint32_t x = 0; x < w; ++x) {
            const int b = row[x * 4], g = row[x * 4 + 1], r = row[x * 4 + 2];
            yrow[x] = static_cast<uint8_t>(((66 * r + 129 * g + 25 * b + 128) >> 8) + 16);
        }
    }
    // Crominancia: promedio de cada bloque 2x2 (los bordes impares repiten el último píxel).
    for (uint32_t y = 0; y < (h + 1) / 2; ++y) {
        const uint32_t y0 = y * 2, y1 = std::min(y0 + 1, h - 1);
        const uint8_t* r0 = src.pixels + static_cast<size_t>(y0) * src.stride;
        const uint8_t* r1 = src.pixels + static_cast<size_t>(y1) * src.stride;
        uint8_t* urow = dst.planes[VPX_PLANE_U] + static_cast<size_t>(y) * dst.stride[VPX_PLANE_U];
        uint8_t* vrow = dst.planes[VPX_PLANE_V] + static_cast<size_t>(y) * dst.stride[VPX_PLANE_V];
        for (uint32_t x = 0; x < (w + 1) / 2; ++x) {
            const uint32_t x0 = x * 2, x1 = std::min(x0 + 1, w - 1);
            const int b = (r0[x0 * 4] + r0[x1 * 4] + r1[x0 * 4] + r1[x1 * 4] + 2) >> 2;
            const int g = (r0[x0 * 4 + 1] + r0[x1 * 4 + 1] + r1[x0 * 4 + 1] + r1[x1 * 4 + 1] + 2) >> 2;
            const int r = (r0[x0 * 4 + 2] + r0[x1 * 4 + 2] + r1[x0 * 4 + 2] + r1[x1 * 4 + 2] + 2) >> 2;
            urow[x] = static_cast<uint8_t>(((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128);
            vrow[x] = static_cast<uint8_t>(((112 * r - 94 * g - 18 * b + 128) >> 8) + 128);
        }
    }
}

void i420_to_bgra(const vpx_image_t& src, uint8_t* dst, uint32_t stride) {
    for (uint32_t y = 0; y < src.d_h; ++y) {
        const uint8_t* yrow = src.planes[VPX_PLANE_Y] + static_cast<size_t>(y) * src.stride[VPX_PLANE_Y];
        const uint8_t* urow = src.planes[VPX_PLANE_U] + static_cast<size_t>(y / 2) * src.stride[VPX_PLANE_U];
        const uint8_t* vrow = src.planes[VPX_PLANE_V] + static_cast<size_t>(y / 2) * src.stride[VPX_PLANE_V];
        uint8_t* out = dst + static_cast<size_t>(y) * stride;
        for (uint32_t x = 0; x < src.d_w; ++x) {
            const int c = yrow[x] - 16, d = urow[x / 2] - 128, e = vrow[x / 2] - 128;
            out[x * 4] = clamp255((298 * c + 516 * d + 128) >> 8);
            out[x * 4 + 1] = clamp255((298 * c - 100 * d - 208 * e + 128) >> 8);
            out[x * 4 + 2] = clamp255((298 * c + 409 * e + 128) >> 8);
            out[x * 4 + 3] = 255;
        }
    }
}

}  // namespace

constexpr unsigned kMaxQuantizer = 52;

struct kr_encoder {
    vpx_codec_ctx_t codec{};
    vpx_image_t frame{};
    bool codec_ready = false;
    bool frame_ready = false;
    uint32_t width = 0, height = 0, fps = 0;
    vpx_codec_enc_cfg_t cfg{};  // la configuración vigente, para cambiar la tasa en vivo
    int64_t pts = -1;           // último pts entregado
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now();
    std::vector<uint8_t> packet;
};

struct kr_decoder {
    vpx_codec_ctx_t codec{};
    bool codec_ready = false;
    std::vector<uint8_t> bgra;
};

extern "C" kr_status kr_encoder_open(uint32_t width, uint32_t height, uint32_t fps, uint32_t bitrate_kbps,
                                     kr_encoder** out) {
    if (out == nullptr) return KR_ERR_ARGUMENT;
    *out = nullptr;
    if (width < 16 || height < 16 || width > 8192 || height > 8192 || fps == 0 || fps > 120 ||
        bitrate_kbps < 50 || bitrate_kbps > 100000) {
        return KR_ERR_ARGUMENT;
    }
    auto* e = new (std::nothrow) kr_encoder();
    if (e == nullptr) return KR_ERR_SYSTEM;
    e->width = width;
    e->height = height;
    e->fps = fps;

    vpx_codec_enc_cfg_t cfg;
    if (vpx_codec_enc_config_default(vpx_codec_vp8_cx(), &cfg, 0) != VPX_CODEC_OK) {
        delete e;
        return KR_ERR_SYSTEM;
    }
    cfg.g_w = width;
    cfg.g_h = height;
    cfg.g_timebase.num = 1;
    cfg.g_timebase.den = static_cast<int>(fps);
    cfg.rc_target_bitrate = bitrate_kbps;
    cfg.rc_end_usage = VPX_CBR;
    cfg.g_lag_in_frames = 0;  // sin retardo: cada imagen produce su paquete enseguida
    cfg.g_error_resilient = VPX_ERROR_RESILIENT_DEFAULT;
    // Entrada 048: fotogramas clave solo a pedido (al empezar, al cambiar el tamaño o para recuperar).
    // Los automáticos (cada 10 s de cuadros) borraban la nitidez ganada al refinar una pantalla quieta.
    cfg.kf_mode = VPX_KF_DISABLED;
    cfg.rc_dropframe_thresh = 0;
    // Entrada 041: búfer de tasa de tiempo real (los valores por omisión permiten segundos de
    // exceso, que se vuelven atraso). Mismo criterio que las videollamadas.
    cfg.rc_buf_initial_sz = 500;
    cfg.rc_buf_optimal_sz = 600;
    cfg.rc_buf_sz = 1000;
    cfg.rc_undershoot_pct = 50;
    cfg.rc_overshoot_pct = 50;
    // Entrada 045: texto nítido. Cuantizador máximo acotado (sin bloques gruesos) y mínimo bajo para que
    // los cuadros de refinamiento de una pantalla quieta lleguen casi sin pérdida.
    cfg.rc_min_quantizer = 2;
    cfg.rc_max_quantizer = kMaxQuantizer;
    const unsigned cores = std::thread::hardware_concurrency();
    cfg.g_threads = std::max(1u, std::min(cores == 0 ? 1u : cores, 4u));

    if (vpx_codec_enc_init(&e->codec, vpx_codec_vp8_cx(), &cfg, 0) != VPX_CODEC_OK) {
        delete e;
        return KR_ERR_SYSTEM;
    }
    e->codec_ready = true;
    e->cfg = cfg;
    // Entrada 045: -8 en lugar de -14 (el más rápido y el de peor imagen). Sigue en tiempo real.
    vpx_codec_control(&e->codec, VP8E_SET_CPUUSED, -8);
    vpx_codec_control(&e->codec, VP8E_SET_SCREEN_CONTENT_MODE, 1);
    vpx_codec_control(&e->codec, VP8E_SET_NOISE_SENSITIVITY, 0);
    // Sin umbral estático: con 1 el codificador salteaba los bloques iguales y una pantalla quieta nunca
    // mejoraba su calidad. Los cuadros sin ningún cambio ya los omite quien captura.
    vpx_codec_control(&e->codec, VP8E_SET_STATIC_THRESHOLD, 0);
    // Un fotograma clave no puede pesar más de 3 cuadros promedio: si no, frena todo lo que sigue.
    vpx_codec_control(&e->codec, VP8E_SET_MAX_INTRA_BITRATE_PCT, 600);
    vpx_codec_control(&e->codec, VP8E_SET_TOKEN_PARTITIONS, 2);  // 4 particiones: decodifica en paralelo

    if (vpx_img_alloc(&e->frame, VPX_IMG_FMT_I420, width, height, 16) == nullptr) {
        kr_encoder_close(e);
        return KR_ERR_SYSTEM;
    }
    e->frame_ready = true;
    *out = e;
    return KR_OK;
}

extern "C" kr_status kr_encoder_encode(kr_encoder* e, const kr_image* image, int force_keyframe, kr_packet* packet) {
    if (e == nullptr || image == nullptr || packet == nullptr || image->pixels == nullptr) return KR_ERR_ARGUMENT;
    packet->data = nullptr;
    packet->size = 0;
    packet->keyframe = 0;
    if (image->width != e->width || image->height != e->height || image->stride < image->width * 4u) {
        return KR_ERR_ARGUMENT;
    }
    bgra_to_i420(*image, e->frame);
    const vpx_enc_frame_flags_t flags = force_keyframe ? VPX_EFLAG_FORCE_KF : 0;
    // Entrada 047: el tiempo de cada cuadro sale del reloj real. Con FPS variables (automáticos, pantalla
    // quieta, red lenta) el control de tasa reparte los bits según el tiempo que pasó de verdad.
    const auto us = std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - e->start);
    int64_t pts = static_cast<int64_t>(us.count()) * e->fps / 1000000;
    if (pts <= e->pts) pts = e->pts + 1;
    const unsigned long duration = e->pts < 0 ? 1 : static_cast<unsigned long>(std::min<int64_t>(pts - e->pts, e->fps));
    e->pts = pts;
    if (vpx_codec_encode(&e->codec, &e->frame, pts, duration, flags, VPX_DL_REALTIME) != VPX_CODEC_OK) {
        return KR_ERR_SYSTEM;
    }
    e->packet.clear();
    vpx_codec_iter_t iter = nullptr;
    try {
        while (const vpx_codec_cx_pkt_t* pkt = vpx_codec_get_cx_data(&e->codec, &iter)) {
            if (pkt->kind != VPX_CODEC_CX_FRAME_PKT) continue;
            const auto* bytes = static_cast<const uint8_t*>(pkt->data.frame.buf);
            e->packet.insert(e->packet.end(), bytes, bytes + pkt->data.frame.sz);
            if (pkt->data.frame.flags & VPX_FRAME_IS_KEY) packet->keyframe = 1;
        }
    } catch (...) {
        packet->keyframe = 0;
        return KR_ERR_SYSTEM;  // ninguna excepción cruza la API en C
    }
    if (e->packet.size() > KR_MAX_PAYLOAD) return KR_ERR_TOO_LARGE;  // no cabría en una trama
    packet->data = e->packet.empty() ? nullptr : e->packet.data();
    packet->size = e->packet.size();
    return KR_OK;
}

extern "C" kr_status kr_encoder_set_bitrate(kr_encoder* e, uint32_t bitrate_kbps) {
    if (e == nullptr || !e->codec_ready || bitrate_kbps < 50 || bitrate_kbps > 100000) return KR_ERR_ARGUMENT;
    if (e->cfg.rc_target_bitrate == bitrate_kbps) return KR_OK;
    vpx_codec_enc_cfg_t cfg = e->cfg;
    cfg.rc_target_bitrate = bitrate_kbps;
    if (vpx_codec_enc_config_set(&e->codec, &cfg) != VPX_CODEC_OK) return KR_ERR_SYSTEM;
    e->cfg = cfg;
    return KR_OK;
}

extern "C" kr_status kr_encoder_set_quality(kr_encoder* e, uint32_t max_quantizer) {
    if (e == nullptr || !e->codec_ready || (max_quantizer != 0 && (max_quantizer < 4 || max_quantizer > 63)))
        return KR_ERR_ARGUMENT;
    const unsigned q = max_quantizer ? max_quantizer : kMaxQuantizer;
    if (e->cfg.rc_max_quantizer == q) return KR_OK;
    vpx_codec_enc_cfg_t cfg = e->cfg;
    cfg.rc_max_quantizer = q;
    cfg.rc_min_quantizer = std::min(cfg.rc_min_quantizer, q);
    if (vpx_codec_enc_config_set(&e->codec, &cfg) != VPX_CODEC_OK) return KR_ERR_SYSTEM;
    // El modo de contenido de pantalla de VP8 vuelve a subir el cuantizador para pagar los cuadros grandes y
    // pisaba el tope (medido en la entrada 048: pedido 10, usado 48, el texto seguía borroso). Se apaga solo
    // durante el refinamiento; los cambios de imagen lo siguen usando.
    vpx_codec_control(&e->codec, VP8E_SET_SCREEN_CONTENT_MODE, max_quantizer ? 0 : 1);
    e->cfg = cfg;
    return KR_OK;
}

extern "C" void kr_encoder_close(kr_encoder* e) {
    if (e == nullptr) return;
    if (e->frame_ready) vpx_img_free(&e->frame);
    if (e->codec_ready) vpx_codec_destroy(&e->codec);
    delete e;
}

extern "C" kr_status kr_decoder_open(kr_decoder** out) {
    if (out == nullptr) return KR_ERR_ARGUMENT;
    *out = nullptr;
    auto* d = new (std::nothrow) kr_decoder();
    if (d == nullptr) return KR_ERR_SYSTEM;
    vpx_codec_dec_cfg_t cfg{};
    const unsigned cores = std::thread::hardware_concurrency();
    cfg.threads = std::max(1u, std::min(cores == 0 ? 1u : cores, 4u));
    if (vpx_codec_dec_init(&d->codec, vpx_codec_vp8_dx(), &cfg, 0) != VPX_CODEC_OK) {
        delete d;
        return KR_ERR_SYSTEM;
    }
    d->codec_ready = true;
    *out = d;
    return KR_OK;
}

extern "C" kr_status kr_decoder_decode(kr_decoder* d, const uint8_t* data, size_t size, kr_image* image) {
    if (d == nullptr || data == nullptr || size == 0 || image == nullptr) return KR_ERR_ARGUMENT;
    if (size > KR_MAX_PAYLOAD) return KR_ERR_TOO_LARGE;
    if (vpx_codec_decode(&d->codec, data, static_cast<unsigned int>(size), nullptr, 0) != VPX_CODEC_OK) {
        return KR_ERR_ARGUMENT;  // datos inválidos o corruptos
    }
    vpx_codec_iter_t iter = nullptr;
    const vpx_image_t* img = vpx_codec_get_frame(&d->codec, &iter);
    if (img == nullptr || img->fmt != VPX_IMG_FMT_I420) return KR_ERR_UNSUPPORTED;
    // Las dimensiones vienen de la red: se acotan antes de reservar memoria.
    if (img->d_w == 0 || img->d_h == 0 || img->d_w > 8192 || img->d_h > 8192) return KR_ERR_UNSUPPORTED;
    const uint32_t stride = img->d_w * 4u;
    try {
        d->bgra.resize(static_cast<size_t>(stride) * img->d_h);
    } catch (...) {
        return KR_ERR_SYSTEM;  // ninguna excepción cruza la API en C
    }
    i420_to_bgra(*img, d->bgra.data(), stride);
    image->pixels = d->bgra.data();
    image->width = img->d_w;
    image->height = img->d_h;
    image->stride = stride;
    return KR_OK;
}

extern "C" void kr_decoder_close(kr_decoder* d) {
    if (d == nullptr) return;
    if (d->codec_ready) vpx_codec_destroy(&d->codec);
    delete d;
}
