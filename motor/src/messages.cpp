// Mensajes de sesión: conversión entre las estructuras públicas de kairos.h y las que
// genera nanopb desde proto/kairos.proto. Toda la validación de contenido está aquí.
#include "kairos/kairos.h"

#include "kairos.pb.h"
#include "utf8.h"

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

// Video y portapapeles sin copia: al codificar se escriben desde el puntero del llamador; al
// decodificar se apunta dentro del búfer de entrada (flujo de memoria de nanopb).
struct Payload {
    const uint8_t* data = nullptr;
    size_t size = 0;
    bool seen = false;
    const uint8_t* source = nullptr;
    size_t length = 0;
};

bool write_payload(pb_ostream_t* stream, const pb_field_t* field, void* const* arg) {
    const auto* v = static_cast<const Payload*>(*arg);
    return pb_encode_tag_for_field(stream, field) && pb_encode_string(stream, v->data, v->size);
}

bool read_payload(pb_istream_t* stream, const pb_field_t*, void** arg) {
    auto* v = static_cast<Payload*>(*arg);
    if (v->seen) return false;  // campo repetido: se rechaza
    // Un campo escalar mal tipado llega en un subflujo temporal de nanopb.
    // Solo se puede devolver una vista del búfer original.
    const uintptr_t offset = reinterpret_cast<uintptr_t>(stream->state) - reinterpret_cast<uintptr_t>(v->source);
    if (offset > v->length || stream->bytes_left > v->length - offset) return false;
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
    pb.capabilities = m->capabilities;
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
    m->capabilities = pb.capabilities & (KR_CAP_MULTI_SESSION | KR_CAP_PRECHAT);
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
        (m->access_proof_size != 0 && m->access_proof_size != 32) ||
        !terminated(m->technician_name, sizeof m->technician_name) ||
        !terminated(m->chat_name, sizeof m->chat_name) || m->verified > 1) {
        return KR_ERR_ARGUMENT;
    }
    kairos_v1_SessionRequest pb = kairos_v1_SessionRequest_init_zero;
    std::memcpy(pb.session_id, m->session_id, KR_SESSION_ID_SIZE);
    pb.access_proof.size = static_cast<pb_size_t>(m->access_proof_size);
    std::memcpy(pb.access_proof.bytes, m->access_proof, m->access_proof_size);
    pb.target_code = m->target_code;
    pb.permissions = m->permissions;
    std::memcpy(pb.technician_name, m->technician_name, sizeof pb.technician_name);
    pb.features = m->features & KR_FEATURES_KNOWN;
    std::memcpy(pb.chat_name, m->chat_name, sizeof pb.chat_name);
    pb.verified = m->verified;
    return encode(kairos_v1_SessionRequest_fields, &pb, out, out_size, written);
}

extern "C" kr_status kr_msg_decode_session_request(const uint8_t* data, size_t size, kr_msg_session_request* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    kairos_v1_SessionRequest pb = kairos_v1_SessionRequest_init_zero;
    const kr_status st = decode(kairos_v1_SessionRequest_fields, &pb, data, size);
    if (st != KR_OK) return st;
    if (all_zero(pb.session_id, KR_SESSION_ID_SIZE) || !valid_code(pb.target_code) || pb.permissions == 0 ||
        !valid_permissions(pb.permissions) || (pb.access_proof.size != 0 && pb.access_proof.size != 32) ||
        pb.verified > 1) {
        return KR_ERR_ARGUMENT;
    }
    std::memcpy(m->session_id, pb.session_id, KR_SESSION_ID_SIZE);
    m->access_proof_size = pb.access_proof.size;
    std::memcpy(m->access_proof, pb.access_proof.bytes, sizeof m->access_proof);
    m->target_code = pb.target_code;
    m->permissions = pb.permissions;
    std::memcpy(m->technician_name, pb.technician_name, sizeof m->technician_name);
    m->features = pb.features & KR_FEATURES_KNOWN;
    std::memcpy(m->chat_name, pb.chat_name, sizeof m->chat_name);
    m->verified = pb.verified;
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
    pb.platform = m->platform;
    pb.features = m->features & KR_FEATURES_KNOWN;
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
    const auto& name = pb.receiver_name;
    if (name.size > 128 || !valid_utf8(name.bytes, name.size)) return KR_ERR_ARGUMENT;
    for (size_t i = 0; i < name.size; ++i) if (name.bytes[i] < 32) return KR_ERR_ARGUMENT;
    std::memcpy(m->receiver_name, name.bytes, name.size);
    m->receiver_name[name.size] = 0;
    m->granted_permissions = pb.granted_permissions;
    m->platform = pb.platform <= KR_PLATFORM_ANDROID ? pb.platform : KR_PLATFORM_UNSPECIFIED;
    m->features = pb.features & KR_FEATURES_KNOWN;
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
    Payload v;
    v.data = m->data;
    v.size = m->size;
    kairos_v1_VideoFrame pb = kairos_v1_VideoFrame_init_zero;
    std::memcpy(pb.session_id, m->session_id, KR_SESSION_ID_SIZE);
    pb.sequence = m->sequence;
    pb.width = m->width;
    pb.height = m->height;
    pb.keyframe = m->keyframe != 0;
    pb.data.funcs.encode = write_payload;
    pb.data.arg = &v;
    return encode(kairos_v1_VideoFrame_fields, &pb, out, out_size, written);
}

extern "C" kr_status kr_msg_decode_video(const uint8_t* data, size_t size, kr_msg_video* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    Payload v;
    kairos_v1_VideoFrame pb = kairos_v1_VideoFrame_init_zero;
    v.source = data;
    v.length = size;
    pb.data.funcs.decode = read_payload;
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

namespace {
bool valid_input(const kr_msg_input& m) {
    if (all_zero(m.session_id, KR_SESSION_ID_SIZE) || m.x > 65535 || m.y > 65535 ||
        !terminated(m.text, sizeof m.text) ||
        !valid_utf8(reinterpret_cast<const uint8_t*>(m.text), std::strlen(m.text))) return false;
    switch (m.kind) {
        case KR_INPUT_MOUSE_MOVE: return true;
        case KR_INPUT_MOUSE_DOWN:
        case KR_INPUT_MOUSE_UP: return m.button >= 1 && m.button <= 3;
        case KR_INPUT_WHEEL: return m.wheel >= -1200 && m.wheel <= 1200 && m.wheel != 0;
        case KR_INPUT_KEY_DOWN:
        case KR_INPUT_KEY_UP: return m.key >= 1 && m.key <= 254;
        case KR_INPUT_TEXT: return m.text[0] != 0;
        default: return false;
    }
}

// nanopb entrega un char[] sin longitud. No permitir que un NUL oculte bytes del campo.
bool input_strings_ok(const uint8_t* data, size_t size) {
    pb_istream_t s = pb_istream_from_buffer(data, size);
    while (s.bytes_left) {
        pb_wire_type_t type;
        uint32_t tag;
        bool eof;
        if (!pb_decode_tag(&s, &type, &tag, &eof)) return false;
        if (tag == kairos_v1_InputEvent_text_tag) {
            pb_istream_t field;
            if (type != PB_WT_STRING || !pb_make_string_substream(&s, &field) ||
                field.bytes_left > 64 || std::memchr(field.state, 0, field.bytes_left) ||
                !pb_close_string_substream(&s, &field)) return false;
        } else if (!pb_skip_field(&s, type)) return false;
    }
    return true;
}
}  // namespace

extern "C" kr_status kr_msg_encode_input(const kr_msg_input* m, uint8_t* out, size_t out_size, size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (!valid_input(*m)) return KR_ERR_ARGUMENT;
    kairos_v1_InputEvent pb = kairos_v1_InputEvent_init_zero;
    std::memcpy(pb.session_id, m->session_id, KR_SESSION_ID_SIZE);
    pb.kind = static_cast<kairos_v1_InputEvent_Kind>(m->kind);
    pb.x = m->x;
    pb.y = m->y;
    pb.button = m->button;
    pb.wheel = m->wheel;
    pb.key = m->key;
    std::memcpy(pb.text, m->text, sizeof pb.text);
    return encode(kairos_v1_InputEvent_fields, &pb, out, out_size, written);
}

extern "C" kr_status kr_msg_decode_input(const uint8_t* data, size_t size, kr_msg_input* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    if (size > KR_MAX_INPUT_PAYLOAD) return KR_ERR_TOO_LARGE;
    kairos_v1_InputEvent pb = kairos_v1_InputEvent_init_zero;
    if (!input_strings_ok(data, size) || decode(kairos_v1_InputEvent_fields, &pb, data, size) != KR_OK)
        return KR_ERR_ARGUMENT;
    kr_msg_input event{};
    std::memcpy(event.session_id, pb.session_id, KR_SESSION_ID_SIZE);
    event.kind = static_cast<uint32_t>(pb.kind);
    event.x = pb.x;
    event.y = pb.y;
    event.button = pb.button;
    event.wheel = pb.wheel;
    event.key = pb.key;
    std::memcpy(event.text, pb.text, sizeof event.text);
    if (!valid_input(event)) return KR_ERR_ARGUMENT;
    *m = event;
    return KR_OK;
}

extern "C" kr_status kr_msg_encode_clipboard(const kr_msg_clipboard* m, uint8_t* out, size_t out_size, size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (all_zero(m->session_id, KR_SESSION_ID_SIZE) || m->size > KR_MAX_CLIPBOARD_TEXT ||
        !valid_utf8(m->text, m->size)) return KR_ERR_ARGUMENT;
    kairos_v1_Clipboard pb = kairos_v1_Clipboard_init_zero;
    std::memcpy(pb.session_id, m->session_id, KR_SESSION_ID_SIZE);
    Payload payload{m->text, m->size, false};
    if (m->size) {
        pb.text.funcs.encode = write_payload;
        pb.text.arg = &payload;
    }
    return encode(kairos_v1_Clipboard_fields, &pb, out, out_size, written);
}

extern "C" kr_status kr_msg_decode_clipboard(const uint8_t* data, size_t size, kr_msg_clipboard* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    if (size > KR_MAX_CLIPBOARD_PAYLOAD) return KR_ERR_TOO_LARGE;
    kairos_v1_Clipboard pb = kairos_v1_Clipboard_init_zero;
    Payload payload;
    payload.source = data;
    payload.length = size;
    pb.text.funcs.decode = read_payload;
    pb.text.arg = &payload;
    if (decode(kairos_v1_Clipboard_fields, &pb, data, size) != KR_OK ||
        all_zero(pb.session_id, KR_SESSION_ID_SIZE) || payload.size > KR_MAX_CLIPBOARD_TEXT ||
        !valid_utf8(payload.data, payload.size)) return KR_ERR_ARGUMENT;
    std::memcpy(m->session_id, pb.session_id, KR_SESSION_ID_SIZE);
    m->text = payload.data;
    m->size = payload.size;
    return KR_OK;
}

// ---- VideoAck y Cursor (entrada 041) ------------------------------------------

extern "C" kr_status kr_msg_encode_video_ack(const kr_msg_video_ack* m, uint8_t* out, size_t out_size,
                                             size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (all_zero(m->session_id, KR_SESSION_ID_SIZE)) return KR_ERR_ARGUMENT;
    kairos_v1_VideoAck pb = kairos_v1_VideoAck_init_zero;
    std::memcpy(pb.session_id, m->session_id, KR_SESSION_ID_SIZE);
    pb.sequence = m->sequence;
    return encode(kairos_v1_VideoAck_fields, &pb, out, out_size, written);
}

extern "C" kr_status kr_msg_decode_video_ack(const uint8_t* data, size_t size, kr_msg_video_ack* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    if (size > KR_MAX_INPUT_PAYLOAD) return KR_ERR_TOO_LARGE;
    kairos_v1_VideoAck pb = kairos_v1_VideoAck_init_zero;
    if (decode(kairos_v1_VideoAck_fields, &pb, data, size) != KR_OK || all_zero(pb.session_id, KR_SESSION_ID_SIZE))
        return KR_ERR_ARGUMENT;
    std::memcpy(m->session_id, pb.session_id, KR_SESSION_ID_SIZE);
    m->sequence = pb.sequence;
    return KR_OK;
}

namespace {
bool valid_cursor(const kr_msg_cursor& m) {
    return !all_zero(m.session_id, KR_SESSION_ID_SIZE) && m.shape <= KR_CURSOR_SHAPE_MAX && m.x <= 65535 &&
           m.y <= 65535 && (m.visible == 0 || m.visible == 1);
}
}  // namespace

extern "C" kr_status kr_msg_encode_cursor(const kr_msg_cursor* m, uint8_t* out, size_t out_size, size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (!valid_cursor(*m)) return KR_ERR_ARGUMENT;
    kairos_v1_Cursor pb = kairos_v1_Cursor_init_zero;
    std::memcpy(pb.session_id, m->session_id, KR_SESSION_ID_SIZE);
    pb.shape = m->shape;
    pb.x = m->x;
    pb.y = m->y;
    pb.visible = m->visible != 0;
    return encode(kairos_v1_Cursor_fields, &pb, out, out_size, written);
}

extern "C" kr_status kr_msg_decode_cursor(const uint8_t* data, size_t size, kr_msg_cursor* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    if (size > KR_MAX_INPUT_PAYLOAD) return KR_ERR_TOO_LARGE;
    kairos_v1_Cursor pb = kairos_v1_Cursor_init_zero;
    if (decode(kairos_v1_Cursor_fields, &pb, data, size) != KR_OK) return KR_ERR_ARGUMENT;
    kr_msg_cursor c{};
    std::memcpy(c.session_id, pb.session_id, KR_SESSION_ID_SIZE);
    c.shape = pb.shape;
    c.x = pb.x;
    c.y = pb.y;
    c.visible = pb.visible ? 1 : 0;
    if (!valid_cursor(c)) return KR_ERR_ARGUMENT;
    *m = c;
    return KR_OK;
}

namespace {
bool valid_chat(const uint8_t* data, size_t size) {
    if (!size || size > 8000 || !valid_utf8(data, size)) return false;
    size_t chars = 0;
    for (size_t i = 0; i < size; ++i) {
        if (!data[i]) return false;
        if ((data[i] & 0xc0) != 0x80) ++chars;
    }
    return chars <= 2000;
}

bool file_text(const uint8_t* s, size_t n) {
    return n && n <= 1020 && valid_utf8(s, n) && !std::memchr(s, 0, n);
}

bool file_name(const uint8_t* s, size_t n) {
    if (!file_text(s, n) || s[n - 1] == '.' || s[n - 1] == ' ') return false;
    size_t base = n, units = 0;
    for (size_t i = 0; i < n; ++i) {
        if (s[i] < 32 || std::strchr("\\/:*?\"<>|", s[i]) ||
            (s[i] == '.' && i && s[i - 1] == '.') ||
            (s[i] == 0xe2 && i + 2 < n && s[i+1] == 0x80 && s[i+2] >= 0xaa && s[i+2] <= 0xae)) return false;
        if ((s[i] & 0xc0) != 0x80) units += s[i] >= 0xf0 ? 2 : 1;
        if (s[i] == '.' && base == n) base = i;
    }
    if (units > 255) return false;
    while (base && s[base - 1] == ' ') --base;
    if (base > 7) return true;
    char word[8]{};
    for (size_t i = 0; i < base; ++i)
        word[i] = static_cast<char>(s[i] >= 'a' && s[i] <= 'z' ? s[i] - 32 : s[i]);
    if (!std::strcmp(word, "CON") || !std::strcmp(word, "NUL") || !std::strcmp(word, "AUX") ||
        !std::strcmp(word, "PRN") || !std::strcmp(word, "CLOCK$") || !std::strcmp(word, "CONIN$") ||
        !std::strcmp(word, "CONOUT$")) return false;
    if (std::strncmp(word, "COM", 3) && std::strncmp(word, "LPT", 3)) return true;
    return !(base == 4 && s[3] >= '0' && s[3] <= '9') &&
           !(base == 5 && s[3] == 0xc2 && (s[4] == 0xb9 || s[4] == 0xb2 || s[4] == 0xb3));
}

bool file_path(const uint8_t* s, size_t n) {
    if (!s || n < 3 || n > 1036 || !((s[0] >= 'A' && s[0] <= 'Z') || (s[0] >= 'a' && s[0] <= 'z')) ||
        s[1] != ':' || s[2] != '\\') return false;
    size_t units = 3;
    for (size_t i = 3, start = 3; i <= n && n > 3; ++i) {
        if (i < n && (s[i] & 0xc0) != 0x80) units += s[i] >= 0xf0 ? 2 : 1;
        if (i == n || s[i] == '\\') {
            if (!file_name(s + start, i - start)) return false;
            start = i + 1;
        }
    }
    return units < 260;
}

// Cada página empieza con sus banderas y contiene solo registros enteros.
bool file_page(const uint8_t* s, size_t n, uint32_t first) {
    if (!n || n > KR_FILE_BLOCK || first >= KR_FILE_ROWS ||
        (s[0] != 0 && s[0] != 1 && s[0] != 3) || (n == 1 && (!s[0] || first))) return false;
    size_t pos = 1;
    while (pos < n) {
        if (n - pos < 21 || ++first > KR_FILE_ROWS) return false;
        const auto kind = s[pos];
        const size_t name = s[pos+17] * 256u + s[pos+18], path = s[pos+19] * 256u + s[pos+20];
        pos += 21;
        if (kind > 5 || name + path > n - pos || (kind < 2 ? (path || !file_name(s + pos, name)) :
            (!file_text(s + pos, name) || !file_path(s + pos + name, path)))) return false;
        pos += name + path;
    }
    return first < KR_FILE_ROWS || s[0] != 0;
}

bool clip_list(const uint8_t* data, size_t size, bool paths) {
    if (!size || size > 1020) return false;
    size_t start = 0;
    for (size_t i = 0; i <= size; ++i) {
        if (i < size && data[i]) continue;
        const size_t n = i - start;
        if (!n || (paths ? n <= 3 || !file_path(data + start, n) : !file_name(data + start, n))) return false;
        start = i + 1;
    }
    return true;
}

bool valid_file(const kr_msg_file& m) {
    if (all_zero(m.session_id, KR_SESSION_ID_SIZE) || !m.id || m.offset > KR_FILE_LIMIT ||
        (m.size && !m.data) || (m.path_size && !file_path(m.path, m.path_size))) return false;
    if (m.op == KR_FILE_DIR || m.op == KR_FILE_BEGIN)
        return (m.op != KR_FILE_DIR || !m.offset) && file_name(m.data, m.size) &&
               (!m.path_size || (m.job && !m.parent && (m.id & 1))) &&
               (!m.job || m.parent || !(m.id & 1) || m.path_size);
    if (m.parent) return false;
    if (m.op == KR_FILE_DONE && m.job) return !m.path_size && !m.size && m.offset == KR_FILE_SKIP;
    if (m.job) return false;
    if (m.op == KR_FILE_CLIPDIR) return !m.offset && !m.path_size && !m.size;
    if (m.op == KR_FILE_CLIPPATH) return !m.offset && m.path_size > 3 && !m.size;
    if (m.op == KR_FILE_CLIPSET) return !m.offset && m.path_size > 3 && clip_list(m.data, m.size, false);
    if (m.op == KR_FILE_CLIPOFFER) return m.offset <= 1 && !m.path_size && clip_list(m.data, m.size, true);
    if (m.op == KR_FILE_LIST) return !m.size && !m.offset;
    if (m.op == KR_FILE_GET || m.op == KR_FILE_TRASH) return m.path_size > 3 && !m.size && !m.offset;
    if (m.op == KR_FILE_MKDIR || m.op == KR_FILE_RENAME)
        return m.path_size >= (m.op == KR_FILE_MKDIR ? 3u : 4u) && !m.offset && file_name(m.data, m.size);
    if (m.path_size) return false;
    switch (m.op) {
        case KR_FILE_PAGE: return file_page(m.data, m.size, m.offset);
        case KR_FILE_NEXT: return !m.size && m.offset && m.offset < KR_FILE_ROWS;
        case KR_FILE_RESULT: return !m.offset && (!m.size || file_text(m.data, m.size));
        case KR_FILE_CONFLICT: return !m.offset && file_name(m.data, m.size);
        case KR_FILE_CHOICE: return !m.size && m.offset >= KR_FILE_REPLACE && m.offset <= KR_FILE_KEEP;
        case KR_FILE_RELEASE: return !m.size && !m.offset;
        case KR_FILE_DATA: return m.size && m.size <= KR_FILE_BLOCK && m.size <= KR_FILE_LIMIT - m.offset;
        case KR_FILE_END: return !m.offset && m.size == 32;
        case KR_FILE_ACK: return !m.size;
        case KR_FILE_DONE: case KR_FILE_CANCEL: return !m.size && !m.offset;
        default: return false;
    }
}
}  // namespace

extern "C" kr_status kr_msg_encode_chat(const kr_msg_chat* m, uint8_t* out, size_t capacity, size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (!valid_chat(m->text, m->size)) return KR_ERR_ARGUMENT;
    return kr_msg_encode_clipboard(m, out, capacity, written);
}

extern "C" kr_status kr_msg_decode_chat(const uint8_t* data, size_t size, kr_msg_chat* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    if (size > KR_MAX_CHAT_PAYLOAD) return KR_ERR_TOO_LARGE;
    kr_msg_chat parsed{};
    if (kr_msg_decode_clipboard(data, size, &parsed) != KR_OK || !valid_chat(parsed.text, parsed.size))
        return KR_ERR_ARGUMENT;
    *m = parsed;
    return KR_OK;
}

extern "C" kr_status kr_msg_encode_file(const kr_msg_file* m, uint8_t* out, size_t capacity, size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (!valid_file(*m)) return KR_ERR_ARGUMENT;
    kairos_v1_FileTransfer pb = kairos_v1_FileTransfer_init_zero;
    std::memcpy(pb.session_id, m->session_id, KR_SESSION_ID_SIZE);
    pb.id = m->id;
    pb.op = m->op;
    pb.offset = m->offset;
    pb.parent = m->parent;
    pb.job = m->job;
    Payload path{m->path, m->path_size, false};
    if (m->path_size) {
        pb.path.funcs.encode = write_payload;
        pb.path.arg = &path;
    }
    Payload payload{m->data, m->size, false};
    if (m->size) {
        pb.data.funcs.encode = write_payload;
        pb.data.arg = &payload;
    }
    return encode(kairos_v1_FileTransfer_fields, &pb, out, capacity, written);
}

extern "C" kr_status kr_msg_decode_file(const uint8_t* data, size_t size, kr_msg_file* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    if (size > KR_MAX_FILE_PAYLOAD) return KR_ERR_TOO_LARGE;
    kairos_v1_FileTransfer pb = kairos_v1_FileTransfer_init_zero;
    Payload payload;
    payload.source = data;
    payload.length = size;
    pb.data.funcs.decode = read_payload;
    pb.data.arg = &payload;
    Payload path;
    path.source = data;
    path.length = size;
    pb.path.funcs.decode = read_payload;
    pb.path.arg = &path;
    if (decode(kairos_v1_FileTransfer_fields, &pb, data, size) != KR_OK) return KR_ERR_ARGUMENT;
    kr_msg_file parsed{};
    std::memcpy(parsed.session_id, pb.session_id, KR_SESSION_ID_SIZE);
    parsed.id = pb.id;
    parsed.op = pb.op;
    parsed.offset = pb.offset;
    parsed.parent = pb.parent;
    parsed.job = pb.job;
    parsed.path = path.data;
    parsed.path_size = path.size;
    parsed.data = payload.data;
    parsed.size = payload.size;
    if (!valid_file(parsed)) return KR_ERR_ARGUMENT;
    *m = parsed;
    return KR_OK;
}

namespace {
bool valid_desktop(uint8_t type, const kr_msg_desktop& m) {
    if (all_zero(m.session_id, KR_SESSION_ID_SIZE)) return false;
    if (type != KR_FRAME_MONITORS) {
        if (m.selected || m.revision || m.count) return false;
        if (type == KR_FRAME_PRIVACY) return m.op >= KR_PRIVACY_ENABLE && m.op <= KR_PRIVACY_DENIED;
        return type == KR_FRAME_SYSTEM && m.op >= KR_SYSTEM_LOCK && m.op <= KR_SYSTEM_FAILED;
    }
    if (!m.revision || m.selected > KR_MAX_MONITORS || m.count > KR_MAX_MONITORS) return false;
    if (m.op == KR_MONITOR_SELECT) return !m.count;
    if (m.op != KR_MONITOR_LIST || !m.count || m.selected > m.count) return false;
    for (uint32_t i = 0; i < m.count; ++i) {
        const auto& r = m.monitors[i];
        if (r.left < -32768 || r.top < -32768 || r.right > 32767 || r.bottom > 32767 ||
            r.left >= r.right || r.top >= r.bottom || (!i && (r.left || r.top))) return false;
    }
    return true;
}
}  // namespace

extern "C" kr_status kr_msg_encode_desktop(uint8_t type, const kr_msg_desktop* m, uint8_t* out,
                                           size_t capacity, size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (!valid_desktop(type, *m)) return KR_ERR_ARGUMENT;
    kairos_v1_Desktop pb = kairos_v1_Desktop_init_zero;
    std::memcpy(pb.session_id, m->session_id, KR_SESSION_ID_SIZE);
    pb.op = m->op;
    pb.selected = m->selected;
    pb.revision = m->revision;
    auto put = [&pb](int32_t v) {
        pb.rectangles.bytes[pb.rectangles.size++] = static_cast<uint8_t>(static_cast<uint16_t>(v) >> 8);
        pb.rectangles.bytes[pb.rectangles.size++] = static_cast<uint8_t>(v);
    };
    for (uint32_t i = 0; i < m->count; ++i) {
        const auto& r = m->monitors[i];
        put(r.left); put(r.top); put(r.right); put(r.bottom);
    }
    return encode(kairos_v1_Desktop_fields, &pb, out, capacity, written);
}

extern "C" kr_status kr_msg_decode_desktop(uint8_t type, const uint8_t* data, size_t size, kr_msg_desktop* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    if (size > KR_MAX_DESKTOP_PAYLOAD) return KR_ERR_TOO_LARGE;
    kairos_v1_Desktop pb = kairos_v1_Desktop_init_zero;
    if (decode(kairos_v1_Desktop_fields, &pb, data, size) != KR_OK || pb.rectangles.size % 8 ||
        pb.rectangles.size > KR_MAX_MONITORS * 8) return KR_ERR_ARGUMENT;
    kr_msg_desktop parsed{};
    std::memcpy(parsed.session_id, pb.session_id, KR_SESSION_ID_SIZE);
    parsed.op = pb.op;
    parsed.selected = pb.selected;
    parsed.revision = pb.revision;
    parsed.count = pb.rectangles.size / 8;
    const uint8_t* p = pb.rectangles.bytes;
    auto get = [&p]() -> int32_t {
        const int v = p[0] * 256 + p[1];
        p += 2;
        return v >= 32768 ? v - 65536 : v;
    };
    for (uint32_t i = 0; i < parsed.count; ++i) parsed.monitors[i] = {get(), get(), get(), get()};
    if (!valid_desktop(type, parsed)) return KR_ERR_ARGUMENT;
    *m = parsed;
    return KR_OK;
}

namespace {
template<size_t N, class Bytes>
bool read_string(char (&out)[N], const Bytes& src) {
    if (src.size >= N || std::memchr(src.bytes, 0, src.size)) return false;
    std::memcpy(out, src.bytes, src.size);
    out[src.size] = 0;
    return true;
}

template<class Bytes>
void write_string(Bytes& out, const char* src) {
    out.size = static_cast<pb_size_t>(std::strlen(src));
    std::memcpy(out.bytes, src, out.size);
}

template<size_t N>
bool clean_string(const char (&text)[N], size_t limit) {
    if (!terminated(text, N)) return false;
    const auto* bytes = reinterpret_cast<const uint8_t*>(text);
    const size_t size = std::strlen(text);
    if (!valid_utf8(bytes, size)) return false;
    size_t count = 0;
    for (size_t i = 0; i < size; ++i) {
        if (bytes[i] < 32 || bytes[i] == 127 || (bytes[i] == 0xc2 && bytes[i+1] <= 0x9f)) return false;
        if ((bytes[i] & 0xc0) != 0x80) ++count;
    }
    return count <= limit;
}

bool valid_settings(const kr_msg_settings& m) {
    if (all_zero(m.session_id, 16) || m.op < KR_SETTINGS_GET || m.op > KR_SETTINGS_ACCESS ||
        m.size > sizeof m.pairs || m.size % 2 || !clean_string(m.name, 64) || !clean_string(m.detail, 256) ||
        (m.size != 0) != (m.op == KR_SETTINGS_APPLY || m.op == KR_SETTINGS_VALUES || m.op == KR_SETTINGS_RESULT))
        return false;
    // ACCESS: contraseña nueva de hasta 128 bytes en detail, o vacío para quitarla. Sin nombre ni pares.
    if (m.op == KR_SETTINGS_ACCESS) return !m.name[0] && std::strlen(m.detail) <= 128;
    if ((m.detail[0] != 0) != (m.op >= KR_SETTINGS_VALUES)) return false;
    constexpr uint8_t limits[] = {0,1,1,1,2,2,1,1,1,1,1,1,1,1,2,4,1,0};
    bool seen[18]{};
    for (size_t i = 0; i < m.size; i += 2) {
        const auto key = m.pairs[i];
        if (!key || key >= sizeof limits || seen[key] || m.pairs[i+1] > limits[key]) return false;
        // Instalación (2) y acceso configurado (8) solo se informan; la contraseña viaja con ACCESS.
        if (m.op == KR_SETTINGS_APPLY && (key == 2 || key == 8)) return false;
        seen[key] = true;
    }
    return !m.name[0] || seen[17];
}

bool valid_prechat(const kr_msg_prechat& m) {
    if (all_zero(m.id, 16) || !valid_code(m.peer) || m.op < KR_PRE_OPEN || m.op > KR_PRE_DELIVERED || m.verified > 1 ||
        m.access > 2 || (m.access && m.op != KR_PRE_DELIVERED) ||
        !clean_string(m.name, 128) || !terminated(m.text, sizeof m.text)) return false;
    return m.op <= KR_PRE_MESSAGE ? valid_chat(reinterpret_cast<const uint8_t*>(m.text), std::strlen(m.text))
                                  : !m.text[0];
}
}  // namespace

extern "C" kr_status kr_msg_encode_settings(const kr_msg_settings* m, uint8_t* out, size_t cap, size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (!valid_settings(*m)) return KR_ERR_ARGUMENT;
    kairos_v1_Settings pb{};
    std::memcpy(pb.session_id, m->session_id, 16);
    pb.op = m->op;
    pb.pairs.size = static_cast<pb_size_t>(m->size);
    std::memcpy(pb.pairs.bytes, m->pairs, m->size);
    write_string(pb.name, m->name);
    write_string(pb.detail, m->detail);
    return encode(kairos_v1_Settings_fields, &pb, out, cap, written);
}

extern "C" kr_status kr_msg_decode_settings(const uint8_t* data, size_t size, kr_msg_settings* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    if (size > KR_MAX_SETTINGS_PAYLOAD) return KR_ERR_TOO_LARGE;
    kairos_v1_Settings pb{};
    kr_msg_settings parsed{};
    if (decode(kairos_v1_Settings_fields, &pb, data, size) != KR_OK || pb.pairs.size > sizeof parsed.pairs ||
        !read_string(parsed.name, pb.name) || !read_string(parsed.detail, pb.detail)) return KR_ERR_ARGUMENT;
    std::memcpy(parsed.session_id, pb.session_id, 16);
    parsed.op = pb.op;
    parsed.size = pb.pairs.size;
    std::memcpy(parsed.pairs, pb.pairs.bytes, parsed.size);
    if (!valid_settings(parsed)) return KR_ERR_ARGUMENT;
    *m = parsed;
    return KR_OK;
}

extern "C" kr_status kr_msg_encode_prechat(const kr_msg_prechat* m, uint8_t* out, size_t cap, size_t* written) {
    KR_CHECK_ENCODE_ARGS(m, out, written);
    if (!valid_prechat(*m)) return KR_ERR_ARGUMENT;
    kairos_v1_Prechat pb{};
    std::memcpy(pb.id, m->id, 16);
    pb.op = m->op;
    pb.peer = m->peer;
    write_string(pb.text, m->text);
    write_string(pb.name, m->name);
    pb.verified = m->verified;
    pb.access = m->access;
    return encode(kairos_v1_Prechat_fields, &pb, out, cap, written);
}

extern "C" kr_status kr_msg_decode_prechat(const uint8_t* data, size_t size, kr_msg_prechat* m) {
    KR_CHECK_DECODE_ARGS(data, size, m);
    if (size > KR_MAX_PRECHAT_PAYLOAD) return KR_ERR_TOO_LARGE;
    kairos_v1_Prechat pb{};
    kr_msg_prechat parsed{};
    if (decode(kairos_v1_Prechat_fields, &pb, data, size) != KR_OK ||
        !read_string(parsed.text, pb.text) || !read_string(parsed.name, pb.name)) return KR_ERR_ARGUMENT;
    std::memcpy(parsed.id, pb.id, 16);
    parsed.op = pb.op;
    parsed.peer = pb.peer;
    parsed.verified = pb.verified;
    parsed.access = pb.access;
    if (!valid_prechat(parsed)) return KR_ERR_ARGUMENT;
    *m = parsed;
    return KR_OK;
}
