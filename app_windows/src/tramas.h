// Tramas del protocolo Kairos (motor/PROTOCOLO.md) sobre un flujo de bytes: armado y lectura
// incremental. Sin Windows ni red, para poder probarlo solo (tests/test_app.cpp).
#pragma once

#include "kairos/kairos.h"

#include <cstring>
#include <vector>

inline std::vector<uint8_t> armar_trama(uint8_t tipo, const uint8_t* carga, size_t n) {
    std::vector<uint8_t> t(KR_FRAME_HEADER_SIZE + n);
    const kr_frame_header h = {tipo, static_cast<uint32_t>(n)};
    if (n > KR_MAX_PAYLOAD || kr_frame_encode_header(&h, t.data(), t.size()) != KR_OK) return {};
    if (n > 0) std::memcpy(t.data() + KR_FRAME_HEADER_SIZE, carga, n);
    return t;
}

class LectorTramas {
public:
    // Aplicar límites específicos antes de esperar o reservar la carga anunciada.
    static bool invalid(const uint8_t* bytes, size_t n) {
        kr_frame_header h{};
        const kr_status st = kr_frame_decode_header(bytes, n, &h);
        if (st == KR_NEED_MORE) return false;
        return st != KR_OK || (h.type == KR_FRAME_CHAT && h.payload_length > KR_MAX_CHAT_PAYLOAD) ||
               (h.type == KR_FRAME_SETTINGS && h.payload_length > KR_MAX_SETTINGS_PAYLOAD) ||
               (h.type == KR_FRAME_PRECHAT && h.payload_length > KR_MAX_PRECHAT_PAYLOAD) ||
               (h.type >= KR_FRAME_MONITORS && h.type <= KR_FRAME_SYSTEM && h.payload_length > KR_MAX_DESKTOP_PAYLOAD) ||
               (h.type == KR_FRAME_FILE && h.payload_length > KR_MAX_FILE_PAYLOAD) ||
               (h.type == KR_FRAME_INPUT && h.payload_length > KR_MAX_INPUT_PAYLOAD) ||
               (h.type == KR_FRAME_CLIPBOARD && h.payload_length > KR_MAX_CLIPBOARD_PAYLOAD);
    }

    // Agrega bytes recibidos. false si el flujo dejó de ser válido: hay que cortar la conexión.
    bool agregar(const uint8_t* datos, size_t n) {
        if (error_) return false;
        buf_.insert(buf_.end(), datos, datos + n);
        if (buf_.size() - inicio_ > 0) {
            error_ = invalid(buf_.data() + inicio_, buf_.size() - inicio_);
        }
        return !error_;
    }

    // Saca la próxima trama completa. false si todavía falta (o si hubo error).
    bool siguiente(uint8_t* tipo, std::vector<uint8_t>* carga) {
        if (error_ || buf_.size() - inicio_ < KR_FRAME_HEADER_SIZE) return false;
        kr_frame_header h;
        if (kr_frame_decode_header(buf_.data() + inicio_, buf_.size() - inicio_, &h) != KR_OK) {
            error_ = true;
            return false;
        }
        const size_t total = KR_FRAME_HEADER_SIZE + h.payload_length;
        if (buf_.size() - inicio_ < total) return false;
        *tipo = h.type;
        carga->assign(buf_.begin() + static_cast<std::ptrdiff_t>(inicio_ + KR_FRAME_HEADER_SIZE),
                      buf_.begin() + static_cast<std::ptrdiff_t>(inicio_ + total));
        inicio_ += total;
        if (inicio_ == buf_.size()) {
            buf_.clear();
            inicio_ = 0;
        } else {
            if (inicio_ > 1024 * 1024) {
                buf_.erase(buf_.begin(), buf_.begin() + static_cast<std::ptrdiff_t>(inicio_));
                inicio_ = 0;
            }
            // Lo que sigue también se valida ya, aunque la cabecera esté incompleta.
            error_ = invalid(buf_.data() + inicio_, buf_.size() - inicio_);
        }
        return true;
    }

    bool error() const { return error_; }
    size_t pendientes() const { return buf_.size() - inicio_; }

private:
    std::vector<uint8_t> buf_;
    size_t inicio_ = 0;
    bool error_ = false;
};
