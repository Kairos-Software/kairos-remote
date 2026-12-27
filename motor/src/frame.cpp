#include "kairos/kairos.h"

namespace {
constexpr uint8_t kMagic0 = 'K';
constexpr uint8_t kMagic1 = 'R';
}

extern "C" const char* kr_version(void) {
    return KAIROS_VERSION;
}

extern "C" kr_status kr_frame_encode_header(const kr_frame_header* header, uint8_t* out, size_t out_size) {
    if (header == nullptr || out == nullptr) return KR_ERR_ARGUMENT;
    if (out_size < KR_FRAME_HEADER_SIZE) return KR_ERR_BUFFER;
    if (header->type < 1 || header->type > KR_FRAME_TYPE_MAX) return KR_ERR_TYPE;
    if (header->payload_length > KR_MAX_PAYLOAD) return KR_ERR_TOO_LARGE;

    const uint32_t n = header->payload_length;
    out[0] = kMagic0;
    out[1] = kMagic1;
    out[2] = static_cast<uint8_t>(KR_PROTOCOL_VERSION);
    out[3] = header->type;
    out[4] = static_cast<uint8_t>(n >> 24);
    out[5] = static_cast<uint8_t>(n >> 16);
    out[6] = static_cast<uint8_t>(n >> 8);
    out[7] = static_cast<uint8_t>(n);
    return KR_OK;
}

extern "C" kr_status kr_frame_decode_header(const uint8_t* data, size_t size, kr_frame_header* header) {
    if (header == nullptr || (data == nullptr && size != 0)) return KR_ERR_ARGUMENT;
    // Rechazar en cuanto un byte disponible sea inválido, sin esperar la cabecera completa.
    if (size >= 1 && data[0] != kMagic0) return KR_ERR_MAGIC;
    if (size >= 2 && data[1] != kMagic1) return KR_ERR_MAGIC;
    if (size >= 3 && static_cast<uint32_t>(data[2]) != KR_PROTOCOL_VERSION) return KR_ERR_VERSION;
    if (size >= 4 && (data[3] < 1 || data[3] > KR_FRAME_TYPE_MAX)) return KR_ERR_TYPE;
    if (size < KR_FRAME_HEADER_SIZE) return KR_NEED_MORE;

    const uint32_t n = (static_cast<uint32_t>(data[4]) << 24) | (static_cast<uint32_t>(data[5]) << 16) |
                       (static_cast<uint32_t>(data[6]) << 8) | static_cast<uint32_t>(data[7]);
    if (n > KR_MAX_PAYLOAD) return KR_ERR_TOO_LARGE;

    header->type = data[3];
    header->payload_length = n;
    return KR_OK;
}
