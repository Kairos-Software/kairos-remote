// Mensajes de sesión: conversión entre las estructuras públicas de kairos.h y las que
// genera nanopb desde proto/kairos.proto. Toda la validación de contenido está aquí.
#include "kairos/kairos.h"

#include "kairos.pb.h"

#include <pb_decode.h>
#include <pb_encode.h>

#include <cstring>

namespace {

bool all_zero(const uint8_t* p, size_t n) {
    uint8_t acc = 0;
    for (size_t i = 0; i < n; ++i) acc |= p[i];
    return acc == 0;
}

bool terminated(const char* s, size_t capacity) {
    return std::memchr(s, '\0', capacity) != nullptr;
}

bool valid_code(uint32_t code) {
    return code >= 100000000u && code <= 999999999u;
}

bool valid_permissions(uint32_t p) {
    return (p & ~static_cast<uint32_t>(KR_PERM_ALL)) == 0;
}

kr_status encode(const pb_msgdesc_t* fields, const void* msg, uint8_t* out, size_t out_size, size_t* written) {
    pb_ostream_t s = pb_ostream_from_buffer(out, out_size);
    if (!pb_encode(&s, fields, msg)) {
        const char* err = PB_GET_ERROR(&s);
        return (err != nullptr && std::strcmp(err, "stream full") == 0) ? KR_ERR_BUFFER : KR_ERR_ARGUMENT;
    }
    *written = s.bytes_written;
    return KR_OK;
}

kr_status decode(const pb_msgdesc_t* fields, void* msg, const uint8_t* data, size_t size) {
    if (size > KR_MAX_PAYLOAD) return KR_ERR_TOO_LARGE;
    pb_istream_t s = pb_istream_from_buffer(data, size);
    return pb_decode(&s, fields, msg) ? KR_OK : KR_ERR_ARGUMENT;
}

#define KR_CHECK_ENCODE_ARGS(m, out, written)                  \
    do {                                                      \
        if ((written) == nullptr) return KR_ERR_ARGUMENT;     \
        *(written) = 0;                                       \
        if ((m) == nullptr || (out) == nullptr) return KR_ERR_ARGUMENT; \
    } while (0)

#define KR_CHECK_DECODE_ARGS(data, size, m)                                    \
    do {                                                                       \
        if ((m) == nullptr || (data) == nullptr || (size) == 0) return KR_ERR_ARGUMENT; \
    } while (0)

// Datos de video sin copia: al codificar se escriben desde el puntero del llamador; al
// decodificar se apunta dentro del búfer de entrada (flujo de memoria de nanopb).
struct VideoData {
    const uint8_t* data = nullptr;
    size_t size = 0;
    bool seen = false;
};

bool write_video_data(pb_ostream_t* stream, const pb_field_t* field, void* const* arg) {
    const auto* v = static_cast<const VideoData*>(*arg);
    return pb_encode_tag_for_field(stream, field) && pb_encode_string(stream, v->data, v->size);
}

bool read_video_data(pb_istream_t* stream, const pb_field_t*, void** arg) {
    auto* v = static_cast<VideoData*>(*arg);
    if (v->seen) return false;  // campo repetido: se rechaza
    v->seen = true;
    v->data = static_cast<const uint8_t*>(stream->state);  // posición actual del búfer
    v->size = stream->bytes_left;
    return pb_read(stream, nullptr, stream->bytes_left);
}

}  // namespace

// ---- Hello -------------------------------------------------------------------

extern "C" kr_status kr_msg_encode_hello(const kr_msg_hello* m, uint8_t* out, size_t out_size, size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (all_zero(m->device_token, KR_DEVICE_TOKEN_SIZE) || !terminated(m->client_version, sizeof m->client_version)) {
        return KR_ERR_ARGUMENT;
    }
    kairos_v1_Hello pb = kairos_v1_Hello_init_zero;
    pb.protocol_version = m->protocol_version;
    std::memcpy(pb.device_token, m->device_token, KR_DEVICE_TOKEN_SIZE);
    std::memcpy(pb.client_version, m->client_version, sizeof pb.client_version);
    return encode(kairos_v1_Hello_fields, &pb, out, out_size, written);
}

extern "C" kr_status kr_msg_decode_hello(const uint8_t* data, size_t size, kr_msg_hello* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    kairos_v1_Hello pb = kairos_v1_Hello_init_zero;
    const kr_status st = decode(kairos_v1_Hello_fields, &pb, data, size);
    if (st != KR_OK) return st;
    if (all_zero(pb.device_token, KR_DEVICE_TOKEN_SIZE)) return KR_ERR_ARGUMENT;
    m->protocol_version = pb.protocol_version;
    std::memcpy(m->device_token, pb.device_token, KR_DEVICE_TOKEN_SIZE);
    std::memcpy(m->client_version, pb.client_version, sizeof m->client_version);
    return KR_OK;
}

// ---- Welcome -----------------------------------------------------------------

namespace {
bool valid_ping(uint32_t s) { return s >= 5u && s <= 300u; }
}  // namespace

extern "C" kr_status kr_msg_encode_welcome(const kr_msg_welcome* m, uint8_t* out, size_t out_size, size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (!valid_code(m->code) || !valid_ping(m->ping_interval)) return KR_ERR_ARGUMENT;
    kairos_v1_Welcome pb = kairos_v1_Welcome_init_zero;
    pb.code = m->code;
    pb.ping_interval = m->ping_interval;
    return encode(kairos_v1_Welcome_fields, &pb, out, out_size, written);
}

extern "C" kr_status kr_msg_decode_welcome(const uint8_t* data, size_t size, kr_msg_welcome* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    kairos_v1_Welcome pb = kairos_v1_Welcome_init_zero;
    const kr_status st = decode(kairos_v1_Welcome_fields, &pb, data, size);
    if (st != KR_OK) return st;
    if (!valid_code(pb.code) || !valid_ping(pb.ping_interval)) return KR_ERR_ARGUMENT;
    m->code = pb.code;
    m->ping_interval = pb.ping_interval;
    return KR_OK;
}

// ---- SessionRequest ----------------------------------------------------------

extern "C" kr_status kr_msg_encode_session_request(const kr_msg_session_request* m, uint8_t* out, size_t out_size,
                                                   size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (all_zero(m->session_id, KR_SESSION_ID_SIZE) || !valid_code(m->target_code) ||
        m->permissions == 0 || !valid_permissions(m->permissions) ||
        !terminated(m->technician_name, sizeof m->technician_name)) {
        return KR_ERR_ARGUMENT;
    }
    kairos_v1_SessionRequest pb = kairos_v1_SessionRequest_init_zero;
    std::memcpy(pb.session_id, m->session_id, KR_SESSION_ID_SIZE);
    pb.target_code = m->target_code;
    pb.permissions = m->permissions;
    std::memcpy(pb.technician_name, m->technician_name, sizeof pb.technician_name);
    return encode(kairos_v1_SessionRequest_fields, &pb, out, out_size, written);
}

extern "C" kr_status kr_msg_decode_session_request(const uint8_t* data, size_t size, kr_msg_session_request* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    kairos_v1_SessionRequest pb = kairos_v1_SessionRequest_init_zero;
    const kr_status st = decode(kairos_v1_SessionRequest_fields, &pb, data, size);
    if (st != KR_OK) return st;
    if (all_zero(pb.session_id, KR_SESSION_ID_SIZE) || !valid_code(pb.target_code) || pb.permissions == 0 ||
        !valid_permissions(pb.permissions)) {
        return KR_ERR_ARGUMENT;
    }
    std::memcpy(m->session_id, pb.session_id, KR_SESSION_ID_SIZE);
    m->target_code = pb.target_code;
    m->permissions = pb.permissions;
    std::memcpy(m->technician_name, pb.technician_name, sizeof m->technician_name);
    return KR_OK;
}

// ---- SessionAccept -----------------------------------------------------------

extern "C" kr_status kr_msg_encode_session_accept(const kr_msg_session_accept* m, uint8_t* out, size_t out_size,
                                                  size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (all_zero(m->session_id, KR_SESSION_ID_SIZE) || m->granted_permissions == 0 ||
        !valid_permissions(m->granted_permissions)) {
        return KR_ERR_ARGUMENT;
    }
    kairos_v1_SessionAccept pb = kairos_v1_SessionAccept_init_zero;
    std::memcpy(pb.session_id, m->session_id, KR_SESSION_ID_SIZE);
    pb.granted_permissions = m->granted_permissions;
    return encode(kairos_v1_SessionAccept_fields, &pb, out, out_size, written);
}

extern "C" kr_status kr_msg_decode_session_accept(const uint8_t* data, size_t size, kr_msg_session_accept* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    kairos_v1_SessionAccept pb = kairos_v1_SessionAccept_init_zero;
    const kr_status st = decode(kairos_v1_SessionAccept_fields, &pb, data, size);
    if (st != KR_OK) return st;
    if (all_zero(pb.session_id, KR_SESSION_ID_SIZE) || pb.granted_permissions == 0 ||
        !valid_permissions(pb.granted_permissions)) {
        return KR_ERR_ARGUMENT;
    }
    std::memcpy(m->session_id, pb.session_id, KR_SESSION_ID_SIZE);
    m->granted_permissions = pb.granted_permissions;
    return KR_OK;
}

// ---- SessionReject -----------------------------------------------------------

extern "C" kr_status kr_msg_encode_session_reject(const kr_msg_session_reject* m, uint8_t* out, size_t out_size,
                                                  size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (all_zero(m->session_id, KR_SESSION_ID_SIZE) || m->reason > static_cast<uint32_t>(_kairos_v1_SessionReject_Reason_MAX)) {
        return KR_ERR_ARGUMENT;
    }
    kairos_v1_SessionReject pb = kairos_v1_SessionReject_init_zero;
    std::memcpy(pb.session_id, m->session_id, KR_SESSION_ID_SIZE);
    pb.reason = static_cast<kairos_v1_SessionReject_Reason>(m->reason);
    return encode(kairos_v1_SessionReject_fields, &pb, out, out_size, written);
}

extern "C" kr_status kr_msg_decode_session_reject(const uint8_t* data, size_t size, kr_msg_session_reject* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    kairos_v1_SessionReject pb = kairos_v1_SessionReject_init_zero;
    const kr_status st = decode(kairos_v1_SessionReject_fields, &pb, data, size);
    if (st != KR_OK) return st;
    const auto reason = static_cast<uint32_t>(pb.reason);
    if (all_zero(pb.session_id, KR_SESSION_ID_SIZE) || reason > static_cast<uint32_t>(_kairos_v1_SessionReject_Reason_MAX)) {
        return KR_ERR_ARGUMENT;
    }
    std::memcpy(m->session_id, pb.session_id, KR_SESSION_ID_SIZE);
    m->reason = reason;
    return KR_OK;
}

// ---- VideoFrame --------------------------------------------------------------

extern "C" kr_status kr_msg_encode_video(const kr_msg_video* m, uint8_t* out, size_t out_size, size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (all_zero(m->session_id, KR_SESSION_ID_SIZE) || m->data == nullptr || m->size == 0 ||
        m->size > KR_MAX_PAYLOAD - 64 || m->width == 0 || m->height == 0 || m->width > 8192 || m->height > 8192) {
        return KR_ERR_ARGUMENT;
    }
    VideoData v;
    v.data = m->data;
    v.size = m->size;
    kairos_v1_VideoFrame pb = kairos_v1_VideoFrame_init_zero;
    std::memcpy(pb.session_id, m->session_id, KR_SESSION_ID_SIZE);
    pb.sequence = m->sequence;
    pb.width = m->width;
    pb.height = m->height;
    pb.keyframe = m->keyframe != 0;
    pb.data.funcs.encode = write_video_data;
    pb.data.arg = &v;
    return encode(kairos_v1_VideoFrame_fields, &pb, out, out_size, written);
}

extern "C" kr_status kr_msg_decode_video(const uint8_t* data, size_t size, kr_msg_video* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    VideoData v;
    kairos_v1_VideoFrame pb = kairos_v1_VideoFrame_init_zero;
    pb.data.funcs.decode = read_video_data;
    pb.data.arg = &v;
    const kr_status st = decode(kairos_v1_VideoFrame_fields, &pb, data, size);
    if (st != KR_OK) return st;
    if (all_zero(pb.session_id, KR_SESSION_ID_SIZE) || !v.seen || v.size == 0 || pb.width == 0 ||
        pb.height == 0 || pb.width > 8192 || pb.height > 8192) {
        return KR_ERR_ARGUMENT;
    }
    std::memcpy(m->session_id, pb.session_id, KR_SESSION_ID_SIZE);
    m->sequence = pb.sequence;
    m->width = pb.width;
    m->height = pb.height;
    m->keyframe = pb.keyframe ? 1 : 0;
    m->data = v.data;
    m->size = v.size;
    return KR_OK;
}

// ---- Close -------------------------------------------------------------------

extern "C" kr_status kr_msg_encode_close(const kr_msg_close* m, uint8_t* out, size_t out_size, size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (all_zero(m->session_id, KR_SESSION_ID_SIZE) || m->reason > static_cast<uint32_t>(_kairos_v1_Close_Reason_MAX)) {
        return KR_ERR_ARGUMENT;
    }
    kairos_v1_Close pb = kairos_v1_Close_init_zero;
    std::memcpy(pb.session_id, m->session_id, KR_SESSION_ID_SIZE);
    pb.reason = static_cast<kairos_v1_Close_Reason>(m->reason);
    return encode(kairos_v1_Close_fields, &pb, out, out_size, written);
}

extern "C" kr_status kr_msg_decode_close(const uint8_t* data, size_t size, kr_msg_close* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    kairos_v1_Close pb = kairos_v1_Close_init_zero;
    const kr_status st = decode(kairos_v1_Close_fields, &pb, data, size);
    if (st != KR_OK) return st;
    const auto reason = static_cast<uint32_t>(pb.reason);
    if (all_zero(pb.session_id, KR_SESSION_ID_SIZE) || reason > static_cast<uint32_t>(_kairos_v1_Close_Reason_MAX)) {
        return KR_ERR_ARGUMENT;
    }
    std::memcpy(m->session_id, pb.session_id, KR_SESSION_ID_SIZE);
    m->reason = reason;
    return KR_OK;
}
