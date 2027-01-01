// Pruebas de los mensajes de sesión (nanopb): ida y vuelta, validaciones y entradas hostiles.
#include "kairos/kairos.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#include <string>

static int failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FALLA %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                   \
        }                                                                 \
    } while (0)

namespace {

void fill(uint8_t* p, size_t n, uint8_t seed) {
    for (size_t i = 0; i < n; ++i) p[i] = static_cast<uint8_t>(seed + i * 7);
}

void test_hello() {
    kr_msg_hello in{};
    in.protocol_version = KR_PROTOCOL_VERSION;
    fill(in.device_token, KR_DEVICE_TOKEN_SIZE, 3);
    std::snprintf(in.client_version, sizeof in.client_version, "%s", "0.1.0");
    uint8_t buf[256];
    size_t n = 0;
    CHECK(kr_msg_encode_hello(&in, buf, sizeof buf, &n) == KR_OK && n > 0);
    kr_msg_hello out{};
    CHECK(kr_msg_decode_hello(buf, n, &out) == KR_OK);
    CHECK(out.protocol_version == 1 && std::memcmp(out.device_token, in.device_token, KR_DEVICE_TOKEN_SIZE) == 0);
    CHECK(std::strcmp(out.client_version, "0.1.0") == 0);

    CHECK(out.capabilities == 0);
    in.capabilities = KR_CAP_MULTI_SESSION;
    CHECK(kr_msg_encode_hello(&in, buf, sizeof buf, &n) == KR_OK && n >= 2);
    CHECK(buf[n-2] == 0x20 && buf[n-1] == 1);
    CHECK(kr_msg_decode_hello(buf, n, &out) == KR_OK && out.capabilities == KR_CAP_MULTI_SESSION);
    CHECK(kr_msg_decode_hello(buf, n-1, &out) != KR_OK);
    buf[n-2] = 0x22;
    CHECK(kr_msg_decode_hello(buf, n, &out) != KR_OK);

    CHECK(kr_msg_encode_hello(&in, buf, 5, &n) == KR_ERR_BUFFER && n == 0);
    kr_msg_hello zero = in;
    std::memset(zero.device_token, 0, KR_DEVICE_TOKEN_SIZE);
    CHECK(kr_msg_encode_hello(&zero, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    kr_msg_hello unterminated = in;
    std::memset(unterminated.client_version, 'x', sizeof unterminated.client_version);
    CHECK(kr_msg_encode_hello(&unterminated, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
}

void test_welcome() {
    uint8_t buf[32];
    size_t n = 0;
    kr_msg_welcome w{123456789, 20};
    CHECK(kr_msg_encode_welcome(&w, buf, sizeof buf, &n) == KR_OK && n > 0);
    kr_msg_welcome w2{};
    CHECK(kr_msg_decode_welcome(buf, n, &w2) == KR_OK && w2.code == 123456789 && w2.ping_interval == 20);
    kr_msg_welcome bad = w;
    bad.code = 99999999;  // 8 cifras
    CHECK(kr_msg_encode_welcome(&bad, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    bad = w;
    bad.ping_interval = 4;
    CHECK(kr_msg_encode_welcome(&bad, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    bad.ping_interval = 301;
    CHECK(kr_msg_encode_welcome(&bad, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    CHECK(kr_msg_encode_welcome(&w, buf, 2, &n) == KR_ERR_BUFFER);
    // Armados a mano: sin intervalo (0), truncado y vacío se rechazan.
    const uint8_t sin_ping[] = {0x08, 0x95, 0x9A, 0xEF, 0x3A};
    CHECK(kr_msg_decode_welcome(sin_ping, sizeof sin_ping, &w2) == KR_ERR_ARGUMENT);
    const uint8_t truncado[] = {0x08, 0x95, 0x9A};
    CHECK(kr_msg_decode_welcome(truncado, sizeof truncado, &w2) == KR_ERR_ARGUMENT);
    CHECK(kr_msg_decode_welcome(buf, 0, &w2) == KR_ERR_ARGUMENT);
}

void test_session_request() {
    kr_msg_session_request in{};
    fill(in.session_id, KR_SESSION_ID_SIZE, 9);
    in.target_code = 123456789;
    in.permissions = KR_PERM_VIEW | KR_PERM_CONTROL;
    std::snprintf(in.technician_name, sizeof in.technician_name, "%s", "Técnico Kairos");
    uint8_t buf[256];
    size_t n = 0;
    CHECK(kr_msg_encode_session_request(&in, buf, sizeof buf, &n) == KR_OK);
    kr_msg_session_request out{};
    CHECK(kr_msg_decode_session_request(buf, n, &out) == KR_OK);
    CHECK(!out.chat_name[0] && !out.verified);  // como las apps anteriores
    {   // 055: nombre del chat y marca de verificado
        kr_msg_session_request named = in;
        strcpy_s(named.chat_name, "Ana · Soporte");
        named.verified = 1;
        uint8_t nb[256];
        size_t nn = 0;
        CHECK(kr_msg_encode_session_request(&named, nb, sizeof nb, &nn) == KR_OK);
        kr_msg_session_request back{};
        CHECK(kr_msg_decode_session_request(nb, nn, &back) == KR_OK && back.verified == 1 &&
              !std::strcmp(back.chat_name, "Ana · Soporte"));
        named.verified = 2;
        CHECK(kr_msg_encode_session_request(&named, nb, sizeof nb, &nn) == KR_ERR_ARGUMENT);
    }
    CHECK(out.target_code == 123456789 && out.permissions == (KR_PERM_VIEW | KR_PERM_CONTROL));
    CHECK(std::memcmp(out.session_id, in.session_id, KR_SESSION_ID_SIZE) == 0);
    CHECK(std::strcmp(out.technician_name, "Técnico Kairos") == 0);

    kr_msg_session_request bad = in;
    bad.target_code = 12345;  // no es un ID de 9 cifras
    CHECK(kr_msg_encode_session_request(&bad, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    bad = in;
    bad.permissions = 64;  // bit desconocido
    CHECK(kr_msg_encode_session_request(&bad, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    bad = in;
    bad.permissions = 0;
    CHECK(kr_msg_encode_session_request(&bad, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);

    // Mensajes armados a mano, como los enviaría un tercero malicioso.
    std::vector<uint8_t> wire = {0x0A, 16};
    for (int i = 0; i < 16; ++i) wire.push_back(static_cast<uint8_t>(i + 1));
    wire.insert(wire.end(), {0x10, 0x95, 0x9A, 0xEF, 0x3A});  // target_code = 123456789
    wire.insert(wire.end(), {0x18, 0x01});                    // permissions = VIEW
    CHECK(kr_msg_decode_session_request(wire.data(), wire.size(), &out) == KR_OK);

    std::vector<uint8_t> long_name = wire;
    long_name.insert(long_name.end(), {0x22, 100});
    long_name.insert(long_name.end(), 100, 'a');  // nombre de 100 bytes: supera el máximo de 64
    CHECK(kr_msg_decode_session_request(long_name.data(), long_name.size(), &out) == KR_ERR_ARGUMENT);

    std::vector<uint8_t> short_id = {0x0A, 15};
    short_id.insert(short_id.end(), 15, 7);  // ID de sesión de 15 bytes
    short_id.insert(short_id.end(), {0x10, 0x95, 0x9A, 0xEF, 0x3A, 0x18, 0x01});
    CHECK(kr_msg_decode_session_request(short_id.data(), short_id.size(), &out) == KR_ERR_ARGUMENT);

    std::vector<uint8_t> perms = wire;
    perms.insert(perms.end(), {0x18, 0x40});  // permisos con bit desconocido (el último valor gana)
    CHECK(kr_msg_decode_session_request(perms.data(), perms.size(), &out) == KR_ERR_ARGUMENT);

    std::vector<uint8_t> no_id = {0x10, 0x95, 0x9A, 0xEF, 0x3A, 0x18, 0x01};  // sin ID de sesión
    CHECK(kr_msg_decode_session_request(no_id.data(), no_id.size(), &out) == KR_ERR_ARGUMENT);

    CHECK(kr_msg_decode_session_request(wire.data(), wire.size() - 3, &out) == KR_ERR_ARGUMENT);  // truncado
}

void test_accept_platform() {
    uint8_t wire[] = {0x0a, 0x10, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 0x10, 7, 0x18, 2};
    kr_msg_session_accept in{}, out{};
    std::memcpy(in.session_id, wire + 2, KR_SESSION_ID_SIZE);
    in.granted_permissions = 7;
    uint8_t buf[64];
    size_t n = 0;
    for (uint32_t platform : {KR_PLATFORM_UNSPECIFIED, KR_PLATFORM_WINDOWS, KR_PLATFORM_ANDROID}) {
        in.platform = platform;
        CHECK(kr_msg_encode_session_accept(&in, buf, sizeof buf, &n) == KR_OK);
        if (platform == KR_PLATFORM_ANDROID) CHECK(n == sizeof wire && std::memcmp(buf, wire, n) == 0);
        CHECK(kr_msg_decode_session_accept(buf, n, &out) == KR_OK);
        CHECK(out.platform == platform && out.granted_permissions == 7);
        CHECK(std::memcmp(in.session_id, out.session_id, KR_SESSION_ID_SIZE) == 0);
    }
    CHECK(kr_msg_decode_session_accept(wire, sizeof wire - 2, &out) == KR_OK);  // versión anterior
    CHECK(out.platform == KR_PLATFORM_UNSPECIFIED);
    out.platform = KR_PLATFORM_ANDROID;
    wire[21] = 7;
    CHECK(kr_msg_decode_session_accept(wire, sizeof wire, &out) == KR_OK);
    CHECK(out.platform == KR_PLATFORM_UNSPECIFIED && out.granted_permissions == 7);
    CHECK(!out.receiver_name[0]);
    std::vector<uint8_t> named(wire, wire + sizeof wire);
    named.insert(named.end(), {0x2a, 2, 'P', 'C'});
    CHECK(kr_msg_decode_session_accept(named.data(), named.size(), &out) == KR_OK);
    CHECK(!std::strcmp(out.receiver_name, "PC"));
    named.back() = 0xff;
    CHECK(kr_msg_decode_session_accept(named.data(), named.size(), &out) != KR_OK);
    wire[19] = 64;
    CHECK(kr_msg_decode_session_accept(wire, sizeof wire, &out) == KR_ERR_ARGUMENT);
}

void test_accept_reject_close() {
    uint8_t buf[128];
    size_t n = 0;
    kr_msg_session_accept a{};
    fill(a.session_id, KR_SESSION_ID_SIZE, 1);
    a.granted_permissions = KR_PERM_VIEW;
    CHECK(kr_msg_encode_session_accept(&a, buf, sizeof buf, &n) == KR_OK);
    kr_msg_session_accept a2{};
    CHECK(kr_msg_decode_session_accept(buf, n, &a2) == KR_OK && a2.granted_permissions == KR_PERM_VIEW);

    kr_msg_session_reject r{};
    fill(r.session_id, KR_SESSION_ID_SIZE, 2);
    r.reason = 1;
    CHECK(kr_msg_encode_session_reject(&r, buf, sizeof buf, &n) == KR_OK);
    kr_msg_session_reject r2{};
    CHECK(kr_msg_decode_session_reject(buf, n, &r2) == KR_OK && r2.reason == 1);
    r.reason = KR_REJECT_OFFLINE;
    CHECK(kr_msg_encode_session_reject(&r, buf, sizeof buf, &n) == KR_OK);
    CHECK(kr_msg_decode_session_reject(buf, n, &r2) == KR_OK && r2.reason == KR_REJECT_OFFLINE);
    r.reason = 99;
    CHECK(kr_msg_encode_session_reject(&r, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    const uint8_t reject_6[] = {0x0A, 16, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 0x10, 6};
    CHECK(kr_msg_decode_session_reject(reject_6, sizeof reject_6, &r2) == KR_OK && r2.reason == KR_REJECT_WRONG_PASSWORD);
    CHECK(kr_msg_encode_session_reject(&r2, buf, sizeof buf, &n) == KR_OK && n == sizeof reject_6);
    CHECK(std::memcmp(buf, reject_6, sizeof reject_6) == 0);

    kr_msg_close c{};
    fill(c.session_id, KR_SESSION_ID_SIZE, 3);
    c.reason = 2;
    CHECK(kr_msg_encode_close(&c, buf, sizeof buf, &n) == KR_OK);
    kr_msg_close c2{};
    CHECK(kr_msg_decode_close(buf, n, &c2) == KR_OK && c2.reason == 2);
    CHECK(std::memcmp(c2.session_id, c.session_id, KR_SESSION_ID_SIZE) == 0);
}

std::string hex_bytes(const uint8_t* p, size_t n) {
    std::string value;
    const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < n; ++i) {
        value += digits[p[i] >> 4];
        value += digits[p[i] & 15];
    }
    return value;
}

void test_access() {
    kr_msg_session_request m{}, back{};
    for (int i = 0; i < 16; ++i) m.session_id[i] = static_cast<uint8_t>(i + 1);
    m.target_code = 960833734;
    m.permissions = 7;
    const std::string expected = "c2b0980d4e38dfe89f87cf6f7ea539e3e323e5ddca0c7a31b90ae2ff70621811";
    const char password[] = "Clave-Prueba-2026";
    CHECK(kr_access_proof(password, sizeof password - 1, m.target_code, m.access_proof) == KR_OK);
    CHECK(hex_bytes(m.access_proof, 32) == expected);
    m.access_proof_size = 32;
    uint8_t buf[256]{};
    size_t n = 0;
    CHECK(kr_msg_encode_session_request(&m, buf, sizeof buf, &n) == KR_OK);
    CHECK(hex_bytes(buf, n) == "0a100102030405060708090a0b0c0d0e0f1010c6d194ca0318072a20" + expected);
    CHECK(kr_msg_decode_session_request(buf, n, &back) == KR_OK && back.access_proof_size == 32);
    CHECK(hex_bytes(back.access_proof, 32) == expected);
    buf[27] = 31;
    CHECK(kr_msg_decode_session_request(buf, 59, &back) == KR_ERR_ARGUMENT);
    m.access_proof_size = 33;
    CHECK(kr_msg_encode_session_request(&m, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    const char other[] = "ñandú 123";
    CHECK(kr_access_proof(other, sizeof other - 1, 123456789, buf) == KR_OK);
    CHECK(hex_bytes(buf, 32) == "6a2038f2a0294e35e3cd12e27857d6305247396cc3b085f59da8bfcb43f4e341");
    CHECK(kr_access_proof("", 0, m.target_code, buf) == KR_ERR_ARGUMENT);
    CHECK(kr_access_proof(nullptr, 1, m.target_code, buf) == KR_ERR_ARGUMENT);
    CHECK(kr_access_proof("x", 1, 0, buf) == KR_ERR_ARGUMENT);
    CHECK(kr_access_proof("\xff", 1, m.target_code, buf) == KR_ERR_ARGUMENT);
    CHECK(kr_access_proof("x", 1, m.target_code, nullptr) == KR_ERR_ARGUMENT);
    CHECK(kr_access_proof(std::string(129, 'x').data(), 129, m.target_code, buf) == KR_ERR_ARGUMENT);
}

void test_control() {
    kr_msg_input m{}, out{};
    uint8_t buf[256]{};
    size_t n = 0;
    auto invalid = [&] { CHECK(kr_msg_encode_input(&m, buf, sizeof buf, &n) == KR_ERR_ARGUMENT); };
    m.kind = 1;
    invalid();
    m.session_id[0] = 1;
    m.x = 65536;
    invalid();
    m.x = 65535;
    m.y = 65536;
    invalid();
    m.y = 123;
    for (unsigned kind = 1; kind <= 7; ++kind) {
        m.kind = kind;
        m.button = 3;
        m.key = 254;
        m.wheel = -1200;
        std::memcpy(m.text, "á", sizeof "á");
        CHECK(kr_msg_encode_input(&m, buf, sizeof buf, &n) == KR_OK);
        CHECK(kr_msg_decode_input(buf, n, &out) == KR_OK);
        CHECK(out.kind == kind && out.x == 65535 && out.y == 123 && out.button == 3 &&
              out.wheel == -1200 && out.key == 254 && std::strcmp(out.text, "á") == 0);
        buf[19] = 8;
        CHECK(kr_msg_decode_input(buf, n, &out) == KR_ERR_ARGUMENT);
    }
    m.kind = 0; invalid();
    m.kind = 8; invalid();
    m.kind = 2; m.button = 0; invalid();
    m.kind = 3; m.button = 4; invalid();
    m.kind = 4; m.wheel = 0; invalid();
    m.wheel = 1201; invalid();
    m.wheel = -1201; invalid();
    m.kind = 5; m.key = 255; invalid();
    m.kind = 6; m.key = 0; invalid();
    m = {};
    m.session_id[0] = 1;
    m.kind = 7; invalid();
    std::memset(m.text, 'x', sizeof m.text); invalid();
    m.text[64] = 0;
    CHECK(kr_msg_encode_input(&m, buf, sizeof buf, &n) == KR_OK);
    CHECK(kr_msg_decode_input(buf, n, &out) == KR_OK);
    buf[n - 1] = 0xff;
    CHECK(kr_msg_decode_input(buf, n, &out) == KR_ERR_ARGUMENT);
    buf[n - 2] = 0;
    CHECK(kr_msg_decode_input(buf, n, &out) == KR_ERR_ARGUMENT);
    m.text[0] = '\xff'; invalid();
    CHECK(kr_msg_decode_input(buf, 4097, &out) == KR_ERR_TOO_LARGE);

    kr_msg_clipboard clip{}, got{};
    CHECK(kr_msg_encode_clipboard(&clip, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    clip.session_id[15] = 1;
    CHECK(kr_msg_encode_clipboard(&clip, buf, sizeof buf, &n) == KR_OK);
    CHECK(kr_msg_decode_clipboard(buf, n, &got) == KR_OK && got.size == 0);
    buf[n] = 0x10;  // El texto debe ser un campo con longitud, nunca un escalar.
    buf[n + 1] = 65;
    CHECK(kr_msg_decode_clipboard(buf, n + 2, &got) == KR_ERR_ARGUMENT);
    clip.size = 1;
    CHECK(kr_msg_encode_clipboard(&clip, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    std::vector<uint8_t> text(KR_MAX_CLIPBOARD_TEXT + 1, 'a'), wire(KR_MAX_CLIPBOARD_PAYLOAD);
    clip.text = text.data();
    clip.size = text.size();
    CHECK(kr_msg_encode_clipboard(&clip, wire.data(), wire.size(), &n) == KR_ERR_ARGUMENT);
    --clip.size;
    CHECK(kr_msg_encode_clipboard(&clip, wire.data(), wire.size(), &n) == KR_OK);
    CHECK(kr_msg_decode_clipboard(wire.data(), n, &got) == KR_OK && got.size == clip.size &&
          got.text == wire.data() + n - clip.size);
    wire[n - 1] = 0xe0;
    CHECK(kr_msg_decode_clipboard(wire.data(), n, &got) == KR_ERR_ARGUMENT);
    CHECK(kr_msg_decode_clipboard(wire.data(), wire.size() + 1, &got) == KR_ERR_TOO_LARGE);
    for (const char* bad : {"\xc0\x80", "\xed\xa0\x80", "\xf4\x90\x80\x80", "\xe0\x80\x80", "\xf0\x80\x80\x80"}) {
        clip.text = reinterpret_cast<const uint8_t*>(bad);
        clip.size = std::strlen(bad);
        CHECK(kr_msg_encode_clipboard(&clip, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    }
}

void test_video() {
    std::vector<uint8_t> payload(200000);
    fill(payload.data(), payload.size(), 5);
    kr_msg_video in{};
    fill(in.session_id, KR_SESSION_ID_SIZE, 4);
    in.sequence = 1234567890123ull;
    in.width = 1366;
    in.height = 768;
    in.keyframe = 1;
    in.data = payload.data();
    in.size = payload.size();
    std::vector<uint8_t> buf(payload.size() + 128);
    size_t n = 0;
    CHECK(kr_msg_encode_video(&in, buf.data(), buf.size(), &n) == KR_OK);
    kr_msg_video out{};
    CHECK(kr_msg_decode_video(buf.data(), n, &out) == KR_OK);
    CHECK(out.sequence == in.sequence && out.width == 1366 && out.height == 768 && out.keyframe == 1);
    CHECK(out.size == payload.size() && std::memcmp(out.data, payload.data(), payload.size()) == 0);
    CHECK(out.data > buf.data() && out.data + out.size <= buf.data() + n);  // sin copia, dentro del búfer

    CHECK(kr_msg_encode_video(&in, buf.data(), 1000, &n) == KR_ERR_BUFFER);
    kr_msg_video bad = in;
    bad.width = 10000;
    CHECK(kr_msg_encode_video(&bad, buf.data(), buf.size(), &n) == KR_ERR_ARGUMENT);
    bad = in;
    bad.size = 0;
    CHECK(kr_msg_encode_video(&bad, buf.data(), buf.size(), &n) == KR_ERR_ARGUMENT);
}

// Encuadre completo: cabecera de trama + mensaje, como viajará por TLS.
void test_frame_with_message() {
    kr_msg_session_accept a{};
    fill(a.session_id, KR_SESSION_ID_SIZE, 8);
    a.granted_permissions = KR_PERM_VIEW;
    uint8_t wire[KR_FRAME_HEADER_SIZE + 64];
    size_t n = 0;
    CHECK(kr_msg_encode_session_accept(&a, wire + KR_FRAME_HEADER_SIZE, sizeof wire - KR_FRAME_HEADER_SIZE, &n) == KR_OK);
    kr_frame_header h{KR_FRAME_SESSION_ACCEPT, static_cast<uint32_t>(n)};
    CHECK(kr_frame_encode_header(&h, wire, sizeof wire) == KR_OK);

    kr_frame_header got{};
    CHECK(kr_frame_decode_header(wire, KR_FRAME_HEADER_SIZE + n, &got) == KR_OK);
    CHECK(got.type == KR_FRAME_SESSION_ACCEPT && got.payload_length == n);
    kr_msg_session_accept back{};
    CHECK(kr_msg_decode_session_accept(wire + KR_FRAME_HEADER_SIZE, got.payload_length, &back) == KR_OK);
    CHECK(std::memcmp(back.session_id, a.session_id, KR_SESSION_ID_SIZE) == 0);
}

// Entradas aleatorias en todos los decodificadores: nunca deben fallar de forma indefinida.
void test_random_input() {
    std::srand(4321);
    int accepted = 0;
    for (int i = 0; i < 2000; ++i) {
        std::vector<uint8_t> junk(1 + std::rand() % 300);
        for (auto& b : junk) b = static_cast<uint8_t>(std::rand());
        kr_msg_hello h{};
        kr_msg_session_request q{};
        kr_msg_session_accept a{};
        kr_msg_session_reject r{};
        kr_msg_video v{};
        kr_msg_close c{};
        kr_msg_input event{};
        kr_msg_clipboard clip{};
        accepted += kr_msg_decode_input(junk.data(), junk.size(), &event) == KR_OK;
        accepted += kr_msg_decode_clipboard(junk.data(), junk.size(), &clip) == KR_OK;
        accepted += kr_msg_decode_hello(junk.data(), junk.size(), &h) == KR_OK;
        accepted += kr_msg_decode_session_request(junk.data(), junk.size(), &q) == KR_OK;
        accepted += kr_msg_decode_session_accept(junk.data(), junk.size(), &a) == KR_OK;
        accepted += kr_msg_decode_session_reject(junk.data(), junk.size(), &r) == KR_OK;
        if (kr_msg_decode_video(junk.data(), junk.size(), &v) == KR_OK) {
            ++accepted;
            CHECK(v.data >= junk.data() && v.data + v.size <= junk.data() + junk.size());
        }
        accepted += kr_msg_decode_close(junk.data(), junk.size(), &c) == KR_OK;
        if (h.client_version[0] != '\0') CHECK(std::memchr(h.client_version, 0, sizeof h.client_version) != nullptr);
    }
    std::printf("entradas aleatorias: 16000 decodificaciones, %d aceptadas tras validar, sin fallos\n", accepted);
}

void test_flow() {  // entrada 041: funciones negociadas, VIDEO_ACK y CURSOR
    uint8_t buf[128];
    size_t n = 0;
    kr_msg_session_request rq{}, rq2{};
    fill(rq.session_id, KR_SESSION_ID_SIZE, 9);
    rq.target_code = 123456789;
    rq.permissions = KR_PERM_VIEW;
    rq.features = 0xFFFFFFFFu;  // bits desconocidos: se descartan
    CHECK(kr_msg_encode_session_request(&rq, buf, sizeof buf, &n) == KR_OK);
    CHECK(kr_msg_decode_session_request(buf, n, &rq2) == KR_OK && rq2.features == KR_FEATURES_KNOWN);
    rq.features = 0;  // una app vieja no escribe el campo
    CHECK(kr_msg_encode_session_request(&rq, buf, sizeof buf, &n) == KR_OK);
    rq2.features = 7;
    CHECK(kr_msg_decode_session_request(buf, n, &rq2) == KR_OK && rq2.features == 0);

    kr_msg_session_accept ac{}, ac2{};
    fill(ac.session_id, KR_SESSION_ID_SIZE, 3);
    ac.granted_permissions = KR_PERM_VIEW;
    ac.features = KR_FEATURE_FLOW | 0x80000000u;
    CHECK(kr_msg_encode_session_accept(&ac, buf, sizeof buf, &n) == KR_OK);
    CHECK(kr_msg_decode_session_accept(buf, n, &ac2) == KR_OK && ac2.features == KR_FEATURE_FLOW);
    const uint8_t extra[] = {0x0a, 0x10, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 0x10, 1, 0x20, 0xff, 3};
    CHECK(kr_msg_decode_session_accept(extra, sizeof extra, &ac2) == KR_OK && ac2.features == KR_FEATURES_KNOWN);

    kr_msg_video_ack a{}, a2{};
    fill(a.session_id, KR_SESSION_ID_SIZE, 5);
    a.sequence = 0xFFFFFFFFFFull;
    CHECK(kr_msg_encode_video_ack(&a, buf, sizeof buf, &n) == KR_OK);
    CHECK(kr_msg_decode_video_ack(buf, n, &a2) == KR_OK && a2.sequence == a.sequence);
    CHECK(std::memcmp(a.session_id, a2.session_id, KR_SESSION_ID_SIZE) == 0);
    CHECK(kr_msg_decode_video_ack(buf, n - 1, &a2) == KR_ERR_ARGUMENT);  // truncado
    kr_msg_video_ack sin_id{};
    CHECK(kr_msg_encode_video_ack(&sin_id, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    const uint8_t solo_secuencia[] = {0x10, 5};
    CHECK(kr_msg_decode_video_ack(solo_secuencia, sizeof solo_secuencia, &a2) == KR_ERR_ARGUMENT);
    CHECK(kr_msg_encode_video_ack(&a, buf, 4, &n) == KR_ERR_BUFFER);

    kr_msg_cursor c{}, c2{};
    fill(c.session_id, KR_SESSION_ID_SIZE, 6);
    c.shape = KR_CURSOR_IBEAM;
    c.x = 65535;
    c.y = 12;
    c.visible = 1;
    CHECK(kr_msg_encode_cursor(&c, buf, sizeof buf, &n) == KR_OK);
    CHECK(kr_msg_decode_cursor(buf, n, &c2) == KR_OK);
    CHECK(c2.shape == KR_CURSOR_IBEAM && c2.x == 65535 && c2.y == 12 && c2.visible == 1);
    kr_msg_cursor bad = c;
    bad.shape = KR_CURSOR_SHAPE_MAX + 1;
    CHECK(kr_msg_encode_cursor(&bad, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    bad = c;
    bad.x = 65536;
    CHECK(kr_msg_encode_cursor(&bad, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    bad = c;
    bad.visible = 2;
    CHECK(kr_msg_encode_cursor(&bad, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    std::vector<uint8_t> wire(buf, buf + n);
    wire.push_back(0x18);  // y = 70000: fuera de rango
    wire.push_back(0xf0);
    wire.push_back(0xa2);
    wire.push_back(0x04);
    CHECK(kr_msg_decode_cursor(wire.data(), wire.size(), &c2) == KR_ERR_ARGUMENT);
    std::vector<uint8_t> grande(KR_MAX_INPUT_PAYLOAD + 1, 0);
    CHECK(kr_msg_decode_cursor(grande.data(), grande.size(), &c2) == KR_ERR_TOO_LARGE);
    CHECK(kr_msg_decode_video_ack(grande.data(), grande.size(), &a2) == KR_ERR_TOO_LARGE);
    CHECK(kr_msg_decode_cursor(nullptr, 3, &c2) == KR_ERR_ARGUMENT);

    {  // mismos bytes que relay/protocolo.py (cursor, video_ack, aceptacion y solicitud con funciones)
        const uint8_t py_cursor[] = {0x0a, 0x10, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
                                     0x10, 0x01, 0x18, 0x64, 0x20, 0xc8, 0x01, 0x28, 0x01};
        const uint8_t py_ack[] = {0x0a, 0x10, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 0x10, 0xac, 0x02};
        const uint8_t py_accept[] = {0x0a, 0x10, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
                                     0x10, 0x01, 0x18, 0x01, 0x20, 0x01};
        const uint8_t py_request[] = {0x0a, 0x10, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16,
                                      0x10, 0x95, 0x9a, 0xef, 0x3a, 0x18, 0x01, 0x30, 0x01};
        kr_msg_cursor pc{};
        std::memcpy(pc.session_id, py_cursor + 2, KR_SESSION_ID_SIZE);
        pc.shape = 1;
        pc.x = 100;
        pc.y = 200;
        pc.visible = 1;
        CHECK(kr_msg_encode_cursor(&pc, buf, sizeof buf, &n) == KR_OK && n == sizeof py_cursor &&
              !std::memcmp(buf, py_cursor, n));
        kr_msg_video_ack pa{};
        std::memcpy(pa.session_id, py_ack + 2, KR_SESSION_ID_SIZE);
        pa.sequence = 300;
        CHECK(kr_msg_encode_video_ack(&pa, buf, sizeof buf, &n) == KR_OK && n == sizeof py_ack &&
              !std::memcmp(buf, py_ack, n));
        kr_msg_session_accept pac{};
        std::memcpy(pac.session_id, py_accept + 2, KR_SESSION_ID_SIZE);
        pac.granted_permissions = 1;
        pac.platform = KR_PLATFORM_WINDOWS;
        pac.features = KR_FEATURE_FLOW;
        CHECK(kr_msg_encode_session_accept(&pac, buf, sizeof buf, &n) == KR_OK && n == sizeof py_accept &&
              !std::memcmp(buf, py_accept, n));
        kr_msg_session_request prq{};
        CHECK(kr_msg_decode_session_request(py_request, sizeof py_request, &prq) == KR_OK);
        CHECK(prq.target_code == 123456789 && prq.features == KR_FEATURE_FLOW);
    }

    kr_frame_header h{};
    const uint8_t ack_hdr[] = {'K', 'R', 1, KR_FRAME_VIDEO_ACK, 0, 0, 0, 4};
    CHECK(kr_frame_decode_header(ack_hdr, sizeof ack_hdr, &h) == KR_OK && h.type == KR_FRAME_VIDEO_ACK);
    const uint8_t cur_hdr[] = {'K', 'R', 1, KR_FRAME_CURSOR, 0, 0, 0, 4};
    CHECK(kr_frame_decode_header(cur_hdr, sizeof cur_hdr, &h) == KR_OK && h.type == KR_FRAME_CURSOR);
    const uint8_t t18[] = {'K', 'R', 1, 18, 0, 0, 0, 4};
    CHECK(kr_frame_decode_header(t18, sizeof t18, &h) == KR_OK);
}

void test_tools() {
    uint8_t buffer[KR_MAX_FILE_PAYLOAD];
    size_t n = 0;
    kr_msg_chat chat{}, decoded{};
    std::memset(chat.session_id, 'x', 16);
    std::string text;
    for (int i = 0; i < 2000; ++i) text += "😀";
    chat.text = reinterpret_cast<const uint8_t*>(text.data());
    chat.size = text.size();
    CHECK(kr_msg_encode_chat(&chat, buffer, sizeof buffer, &n) == KR_OK);
    CHECK(kr_msg_decode_chat(buffer, n, &decoded) == KR_OK && decoded.size == 8000);
    for (const std::string& bad : {std::string(2001, 'a'), std::string(), std::string("\xFF"), std::string("a\0", 2)}) {
        chat.text = reinterpret_cast<const uint8_t*>(bad.data());
        chat.size = bad.size();
        CHECK(kr_msg_encode_chat(&chat, buffer, sizeof buffer, &n) == KR_ERR_ARGUMENT);
        if (kr_msg_encode_clipboard(&chat, buffer, sizeof buffer, &n) == KR_OK)
            CHECK(kr_msg_decode_chat(buffer, n, &decoded) == KR_ERR_ARGUMENT);
    }
    kr_msg_file file{}, parsed{};
    std::memset(file.session_id, 'x', 16);
    file.id = 1;
    file.op = KR_FILE_DATA;
    file.offset = 32;
    file.data = reinterpret_cast<const uint8_t*>("abc");
    file.size = 3;
    CHECK(kr_msg_encode_file(&file, buffer, sizeof buffer, &n) == KR_OK);
    const uint8_t tail[] = {16, 1, 24, 3, 32, 32, 42, 3, 'a', 'b', 'c'};
    CHECK(n == 18 + sizeof tail && !std::memcmp(buffer + 18, tail, sizeof tail));
    CHECK(kr_msg_decode_file(buffer, n, &parsed) == KR_OK && parsed.offset == 32 && parsed.id == 1 &&
          parsed.size == 3 && !std::memcmp(parsed.data, "abc", 3));
    CHECK(kr_msg_decode_file(buffer, n - 1, &parsed) != KR_OK);
    file.size = KR_FILE_BLOCK + 1;
    CHECK(kr_msg_encode_file(&file, buffer, sizeof buffer, &n) == KR_ERR_ARGUMENT);
    file.size = 3;
    file.op = KR_FILE_BEGIN;
    file.offset = KR_FILE_LIMIT;
    CHECK(kr_msg_encode_file(&file, buffer, sizeof buffer, &n) == KR_OK);
    ++file.offset;
    CHECK(kr_msg_encode_file(&file, buffer, sizeof buffer, &n) == KR_ERR_ARGUMENT);
    file.offset = 0;
    file.op = KR_FILE_END;
    CHECK(kr_msg_encode_file(&file, buffer, sizeof buffer, &n) == KR_ERR_ARGUMENT);
    auto manager = [&](uint32_t op, const char* path, const char* text, uint32_t offset, uint32_t job = 0) {
        file.op = op;
        file.path = reinterpret_cast<const uint8_t*>(path);
        file.path_size = std::strlen(path);
        file.data = reinterpret_cast<const uint8_t*>(text);
        file.size = std::strlen(text);
        file.offset = offset;
        file.job = job;
        if (kr_msg_encode_file(&file, buffer, sizeof buffer, &n) != KR_OK) return false;
        return kr_msg_decode_file(buffer, n, &parsed) == KR_OK && parsed.op == op && parsed.job == job &&
            parsed.offset == offset && parsed.size == file.size && parsed.path_size == file.path_size &&
            (!file.path_size || !std::memcmp(parsed.path, path, file.path_size));
    };
    CHECK(manager(KR_FILE_LIST, "", "", 0));
    CHECK(manager(KR_FILE_PAGE, "", "\1", 0));
    CHECK(manager(KR_FILE_NEXT, "", "", 1));
    CHECK(manager(KR_FILE_GET, "D:\\a", "", 0));
    CHECK(manager(KR_FILE_MKDIR, "C:\\", "niños", 0));
    CHECK(manager(KR_FILE_RENAME, "C:\\datos", "otros", 0));
    CHECK(manager(KR_FILE_TRASH, "E:\\carpeta", "", 0));
    CHECK(manager(KR_FILE_RESULT, "", "Acceso denegado", 0));
    CHECK(manager(KR_FILE_CONFLICT, "", "x.txt", 0));
    CHECK(manager(KR_FILE_CHOICE, "", "", KR_FILE_SKIP));
    CHECK(manager(KR_FILE_RELEASE, "", "", 0));
    CHECK(manager(KR_FILE_CLIPDIR, "", "", 0));
    CHECK(manager(KR_FILE_CLIPPATH, "D:\\tmp", "", 0));
    CHECK(manager(KR_FILE_CLIPSET, "D:\\tmp", "a", 0));
    CHECK(manager(KR_FILE_CLIPOFFER, "", "D:\\ñ", 1));
    CHECK(!manager(KR_FILE_CLIPDIR, "", "a", 0));
    CHECK(!manager(KR_FILE_CLIPPATH, "C:\\", "", 0));
    CHECK(!manager(KR_FILE_CLIPSET, "C:\\tmp", "..", 0));
    CHECK(!manager(KR_FILE_CLIPSET, "C:\\tmp", "a", 0, 1));
    CHECK(!manager(KR_FILE_CLIPOFFER, "", "C:\\a", 2));
    CHECK(!manager(KR_FILE_CLIPOFFER, "", "C:\\a:b", 0));
    auto list = [&](uint32_t op, const std::string& bytes) {
        file.op = op;
        file.path = reinterpret_cast<const uint8_t*>("C:\\tmp");
        file.path_size = op == KR_FILE_CLIPSET ? 6 : 0;
        file.data = reinterpret_cast<const uint8_t*>(bytes.data());
        file.size = bytes.size();
        return kr_msg_encode_file(&file, buffer, sizeof buffer, &n) == KR_OK &&
               kr_msg_decode_file(buffer, n, &parsed) == KR_OK && parsed.size == bytes.size() &&
               !std::memcmp(parsed.data, bytes.data(), parsed.size);
    };
    CHECK(list(KR_FILE_CLIPOFFER, std::string("C:\\a\0D:\\b", 9)));
    CHECK(!list(KR_FILE_CLIPOFFER, std::string("C:\\a\0NUL", 8)));
    CHECK(!list(KR_FILE_CLIPSET, std::string("a\0\0b", 4)));
    CHECK(!list(KR_FILE_CLIPSET, std::string("a\0", 2)));
    std::string names(255, 'a');
    for (int i = 0; i < 3; ++i) names += '\0' + std::string(254, 'b');
    CHECK(list(KR_FILE_CLIPSET, names));
    CHECK(!list(KR_FILE_CLIPSET, names + "c"));
    CHECK(manager(KR_FILE_BEGIN, "C:\\Destino", "x", KR_FILE_LIMIT, 12));
    CHECK(manager(KR_FILE_DIR, "C:\\Destino", "x", 0, 12));
    CHECK(!manager(KR_FILE_DIR, "C:\\Destino", "x", 0));
    CHECK(!manager(KR_FILE_PAGE, "", "\1abc", 0));
    CHECK(!manager(KR_FILE_NEXT, "", "", KR_FILE_ROWS));
    CHECK(!manager(KR_FILE_CHOICE, "", "", 4));
    for (auto bad : {"..", "C:rel", "C:\\..\\x", "C:\\NUL", "C:\\COM¹.txt", "\\\\equipo\\ruta",
                     "C:\\datos\\", "C:\\d:flujo", "C:\\.\\x", "D:\\datos "})
        CHECK(!manager(KR_FILE_LIST, bad, "", 0));
    file.id = 0;
    file.op = KR_FILE_DIR;
    CHECK(kr_msg_encode_file(&file, buffer, sizeof buffer, &n) == KR_ERR_ARGUMENT);
}

void test_desktop() {
    kr_msg_desktop m{}, out{};
    uint8_t buf[KR_MAX_DESKTOP_PAYLOAD]{};
    size_t n = 0;
    std::memset(m.session_id, 'x', sizeof m.session_id);
    m.op = KR_MONITOR_LIST;
    m.selected = 2;
    m.revision = 1;
    m.count = 2;
    m.monitors[0] = {0, 0, 1920, 1080};
    m.monitors[1] = {-1280, -80, 0, 944};
    CHECK(kr_msg_encode_desktop(KR_FRAME_MONITORS, &m, buf, sizeof buf, &n) == KR_OK);
    const uint8_t tail[] = {0x10,1,0x18,2,0x20,1,0x2a,16,0,0,0,0,7,128,4,56,251,0,255,176,0,0,3,176};
    CHECK(n == 18 + sizeof tail && !std::memcmp(buf + 18, tail, sizeof tail));
    CHECK(kr_msg_decode_desktop(KR_FRAME_MONITORS, buf, n, &out) == KR_OK &&
          out.monitors[1].left == -1280 && out.monitors[1].top == -80 && out.selected == 2);
    CHECK(kr_msg_decode_desktop(KR_FRAME_MONITORS, buf, n - 1, &out) == KR_ERR_ARGUMENT);
    CHECK(kr_msg_decode_desktop(KR_FRAME_PRIVACY, buf, n, &out) == KR_ERR_ARGUMENT);
    CHECK(kr_msg_decode_desktop(KR_FRAME_SYSTEM, buf, sizeof buf + 1, &out) == KR_ERR_TOO_LARGE);
    buf[21] = 3;
    CHECK(kr_msg_decode_desktop(KR_FRAME_MONITORS, buf, n, &out) == KR_ERR_ARGUMENT);
    m.monitors[1].right = -1280;
    CHECK(kr_msg_encode_desktop(KR_FRAME_MONITORS, &m, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    m.op = KR_MONITOR_SELECT;
    m.count = 0;
    m.selected = 17;
    CHECK(kr_msg_encode_desktop(KR_FRAME_MONITORS, &m, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    m.selected = m.revision = 0;
    for (uint32_t op = KR_PRIVACY_ENABLE; op <= KR_SYSTEM_FAILED; ++op) {
        m.op = op;
        const uint8_t type = static_cast<uint8_t>(op <= KR_PRIVACY_DENIED ? KR_FRAME_PRIVACY : KR_FRAME_SYSTEM);
        CHECK(kr_msg_encode_desktop(type, &m, buf, sizeof buf, &n) == KR_OK);
        CHECK(kr_msg_decode_desktop(type, buf, n, &out) == KR_OK && out.op == op);
        buf[n - 1] = 15;
        CHECK(kr_msg_decode_desktop(type, buf, n, &out) == KR_ERR_ARGUMENT);
    }
}

void test_chat_settings() {
    uint8_t buf[8192]{};
    size_t n = 0;
    kr_msg_prechat a{}, b{};
    a.id[0] = 1;
    a.peer = 111222333;
    a.op = KR_PRE_OPEN;
    std::memset(a.text, 'a', 2000);
    CHECK(kr_msg_encode_prechat(&a, buf, sizeof buf, &n) == KR_OK);
    CHECK(kr_msg_decode_prechat(buf, n, &b) == KR_OK && b.peer == a.peer && !std::strcmp(a.text, b.text));
    buf[n-1] = 0;
    CHECK(kr_msg_decode_prechat(buf, n, &b) == KR_ERR_ARGUMENT);
    a.text[2000] = 'a';
    CHECK(kr_msg_encode_prechat(&a, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    a.op = KR_PRE_READ;
    CHECK(kr_msg_encode_prechat(&a, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    a.text[0] = 0;
    CHECK(kr_msg_encode_prechat(&a, buf, sizeof buf, &n) == KR_OK);
    // 055: nombre del chat y marca de verificado (solo 0 o 1).
    kr_msg_prechat verifiedIn{}, verifiedOut{};
    verifiedIn.id[0] = 9;
    verifiedIn.peer = 123456789;
    verifiedIn.op = KR_PRE_OPEN;
    strcpy_s(verifiedIn.text, "hola");
    strcpy_s(verifiedIn.name, "Ana de Soporte");
    verifiedIn.verified = 1;
    CHECK(kr_msg_encode_prechat(&verifiedIn, buf, sizeof buf, &n) == KR_OK);
    CHECK(kr_msg_decode_prechat(buf, n, &verifiedOut) == KR_OK && verifiedOut.verified == 1 &&
          !std::strcmp(verifiedOut.name, "Ana de Soporte"));
    verifiedIn.verified = 2;
    CHECK(kr_msg_encode_prechat(&verifiedIn, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    // 056: aviso de entrega con el estado del acceso con contraseña (solo en DELIVERED, de 0 a 2).
    kr_msg_prechat delivered{};
    delivered.id[0] = 9;
    delivered.peer = 123456789;
    delivered.op = KR_PRE_DELIVERED;
    delivered.access = 2;
    CHECK(kr_msg_encode_prechat(&delivered, buf, sizeof buf, &n) == KR_OK);
    CHECK(kr_msg_decode_prechat(buf, n, &verifiedOut) == KR_OK && verifiedOut.access == 2 &&
          verifiedOut.op == KR_PRE_DELIVERED);
    delivered.access = 3;
    CHECK(kr_msg_encode_prechat(&delivered, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    delivered.access = 1;
    delivered.op = KR_PRE_OPEN;
    strcpy_s(delivered.text, "x");
    CHECK(kr_msg_encode_prechat(&delivered, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    kr_msg_settings in{}, out{};
    in.session_id[0] = 2;
    in.op = KR_SETTINGS_APPLY;
    in.size = 2;
    in.pairs[0] = 15;
    in.pairs[1] = 4;
    CHECK(kr_msg_encode_settings(&in, buf, sizeof buf, &n) == KR_OK);
    CHECK(kr_msg_decode_settings(buf, n, &out) == KR_OK && out.pairs[1] == 4);
    buf[n-1] = 5;
    CHECK(kr_msg_decode_settings(buf, n, &out) == KR_ERR_ARGUMENT);
    for (int key : {0, 2, 8, 18, 255}) {
        in.pairs[0] = static_cast<uint8_t>(key);
        in.pairs[1] = 0;
        CHECK(kr_msg_encode_settings(&in, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    }
    // 055, decisión del propietario: los ajustes sensibles también se aplican desde la sesión.
    for (int key : {3, 7, 9, 10, 11, 12, 13, 16}) {
        in.pairs[0] = static_cast<uint8_t>(key);
        in.pairs[1] = 1;
        CHECK(kr_msg_encode_settings(&in, buf, sizeof buf, &n) == KR_OK);
    }
    kr_msg_settings access{};
    access.session_id[0] = 2;
    access.op = KR_SETTINGS_ACCESS;
    strcpy_s(access.detail, "Nueva-clave-1");
    CHECK(kr_msg_encode_settings(&access, buf, sizeof buf, &n) == KR_OK);
    CHECK(kr_msg_decode_settings(buf, n, &out) == KR_OK && !std::strcmp(out.detail, "Nueva-clave-1"));
    access.detail[0] = 0;  // quitar
    CHECK(kr_msg_encode_settings(&access, buf, sizeof buf, &n) == KR_OK);
    std::memset(access.detail, 'x', 129);
    access.detail[129] = 0;
    CHECK(kr_msg_encode_settings(&access, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    strcpy_s(access.detail, "con\ncontrol");
    CHECK(kr_msg_encode_settings(&access, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    strcpy_s(access.detail, "ok-clave-1");
    access.size = 2;
    access.pairs[0] = 8;
    CHECK(kr_msg_encode_settings(&access, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    const uint32_t accessOp = access.op, resultOp = KR_SETTINGS_RESULT;  // variables: evita C4127
    CHECK(KR_SETTINGS_FROM_TECHNICIAN(accessOp) && !KR_SETTINGS_FROM_TECHNICIAN(resultOp));
}

void test_arguments() {
    uint8_t buf[16] = {1};
    size_t n = 0;
    kr_msg_hello h{};
    CHECK(kr_msg_encode_hello(nullptr, buf, sizeof buf, &n) == KR_ERR_ARGUMENT);
    CHECK(kr_msg_encode_hello(&h, buf, sizeof buf, nullptr) == KR_ERR_ARGUMENT);
    CHECK(kr_msg_decode_hello(nullptr, 4, &h) == KR_ERR_ARGUMENT);
    CHECK(kr_msg_decode_hello(buf, 0, &h) == KR_ERR_ARGUMENT);
    CHECK(kr_msg_decode_hello(buf, sizeof buf, nullptr) == KR_ERR_ARGUMENT);
}

}  // namespace

int main() {
    test_hello();
    test_welcome();
    test_session_request();
    test_accept_platform();
    test_accept_reject_close();
    test_access();
    test_control();
    test_video();
    test_frame_with_message();
    test_random_input();
    test_flow();
    test_tools();
    test_desktop();
    test_arguments();
    test_chat_settings();
    if (failures == 0) std::printf("OK: todas las pruebas de mensajes\n");
    return failures == 0 ? 0 : 1;
}
