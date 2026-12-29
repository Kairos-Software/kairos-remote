// Pruebas Win32 sin tocar el escritorio ni el perfil real. Solo el servidor de prueba
// escucha en 127.0.0.1. La autorización se comprueba antes de arrancar la captura.
#include "sesion.h"
#include "control.h"
#include "teclado_android.h"
#include "identidad.h"
#include "trabajador.h"
#include "tramas.h"
#include <cstdio>
#include <cstdlib>

#define CHECK(c) do { if (!(c)) { std::printf("FALLA línea %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

constexpr uint32_t localCode = 960833734;
constexpr char testPassword[] = "Clave-Prueba-2026";
uint8_t testProof[32]{};

Vista leer_vista() { return {Estado::EnLinea, localCode, 200}; }
Carga cargar_identidad(const std::wstring&, Identidad* id) {
    id->codigo = localCode;
    id->token[0] = 1;
    return Carga::Ok;
}
void borrar(Identidad* id) { *id = {}; }
bool load_access(const std::wstring&, uint32_t code, uint8_t proof[32]) {
    std::memcpy(proof, testProof, 32);
    return code == localCode;
}

namespace {
void test_events() {
    for (const kr_frame_header& h : {kr_frame_header{KR_FRAME_INPUT, KR_MAX_INPUT_PAYLOAD + 1},
                                    kr_frame_header{KR_FRAME_CLIPBOARD, KR_MAX_CLIPBOARD_PAYLOAD + 1}}) {
        uint8_t header[KR_FRAME_HEADER_SIZE];
        LectorTramas reader;
        CHECK(kr_frame_encode_header(&h, header, sizeof header) == KR_OK);
        CHECK(!reader.agregar(header, sizeof header) && reader.error());
    }
    const RECT rect{50, 100, 151, 201};
    kr_msg_input m{};
    CHECK(!normalize_point(rect, {49, 150}, false, m));
    CHECK(!normalize_point({}, {0, 0}, true, m));
    CHECK(normalize_point(rect, {50, 100}, false, m) && !m.x && !m.y);
    CHECK(normalize_point(rect, {150, 200}, false, m) && m.x == 65535 && m.y == 65535);
    CHECK(normalize_point(rect, {0, 220}, true, m) && !m.x && m.y == 65535);
    INPUT events[128];
    CHECK(!build_inputs(m, events));
    m.kind = KR_INPUT_MOUSE_DOWN;
    CHECK(!build_inputs(m, events));
    m.button = 3;
    CHECK(build_inputs(m, events) == 1 && events[0].mi.dy == 65535 &&
          events[0].mi.dwFlags == (MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE | MOUSEEVENTF_MIDDLEDOWN));
    Pressed state;
    state.record(m);
    m.kind = KR_INPUT_KEY_DOWN;
    m.key = VK_RCONTROL;
    state.record(m);
    CHECK(state.dragging() && build_inputs(m, events) == 1 && events[0].ki.dwFlags == KEYEVENTF_EXTENDEDKEY);
    CHECK(!extended_key('A'));
    int releases = 0;
    state.release([&](const kr_msg_input& up) {
        CHECK(build_inputs(up, events) == 1);
        CHECK((up.key == VK_RCONTROL && (events[0].ki.dwFlags & KEYEVENTF_KEYUP)) ||
              (up.button == 3 && (events[0].mi.dwFlags & MOUSEEVENTF_MIDDLEUP)));
        ++releases;
    });
    CHECK(releases == 2 && !state.dragging() && !state.keys[VK_RCONTROL]);
    m.kind = KR_INPUT_TEXT;
    std::memcpy(m.text, "ñ😀", sizeof "ñ😀");
    CHECK(build_inputs(m, events) == 6 && events[0].ki.wScan == 0xf1 &&
          events[1].ki.dwFlags == (KEYEVENTF_UNICODE | KEYEVENTF_KEYUP));
    m.kind = KR_INPUT_WHEEL;
    m.wheel = -120;
    CHECK(build_inputs(m, events) == 1 && static_cast<LONG>(events[0].mi.mouseData) == -120);
}

void test_attempts() {
    AccessAttempts attempts;
    uint8_t other[32]{};
    CHECK(!attempts.verify(0, false, testProof, testProof));
    for (unsigned i = 1; i <= 4; ++i) CHECK(!attempts.verify(i * 100, true, testProof, other));
    CHECK(!attempts.verify(600399, true, testProof, testProof));
    CHECK(attempts.verify(600400, true, testProof, testProof));
    for (unsigned i = 1; i <= 5; ++i) CHECK(!attempts.verify(600400 + i * 150000, true, testProof, other));
    CHECK(!attempts.blocked(1350400));
}

SOCKET peer = INVALID_SOCKET;
template<class Message, class Encode>
void transmit(uint8_t type, const Message& m, Encode encode) {
    uint8_t buf[512];
    size_t n;
    CHECK(encode(&m, buf, sizeof buf, &n) == KR_OK);
    const auto frame = armar_trama(type, buf, n);
    const int size = static_cast<int>(frame.size());
    CHECK(send(peer, reinterpret_cast<const char*>(frame.data()), size, 0) == size);
}
void receive(uint8_t* data, size_t n) {
    while (n) {
        const int got = recv(peer, reinterpret_cast<char*>(data), static_cast<int>(n), 0);
        CHECK(got > 0);
        n -= got;
        data += got;
    }
}
template<class Message, class Decode>
void expect(uint8_t type, Message& m, Decode decode) {
    uint8_t buf[512];
    receive(buf, KR_FRAME_HEADER_SIZE);
    kr_frame_header h{};
    CHECK(kr_frame_decode_header(buf, KR_FRAME_HEADER_SIZE, &h) == KR_OK && h.type == type && h.payload_length <= sizeof buf);
    receive(buf, h.payload_length);
    CHECK(decode(buf, h.payload_length, &m) == KR_OK);
}
template<class Condition> void wait_until(Condition ok) {
    for (int i = 0; i < 500; ++i) {
        if (ok()) return;
        Sleep(5);
    }
    CHECK(false);
}

void test_sessions() {
    SOCKET listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    CHECK(bind(listener, reinterpret_cast<sockaddr*>(&a), sizeof a) == 0 && listen(listener, 1) == 0);
    int len = sizeof a;
    CHECK(getsockname(listener, reinterpret_cast<sockaddr*>(&a), &len) == 0);
    ConfigSesiones config;
    std::wstring error;
    CHECK(parse_relay_url(L"tcp://127.0.0.1:" + std::to_wstring(ntohs(a.sin_port)), &config.url, &error));
    HWND window = CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, nullptr, nullptr);
    CHECK(window && iniciar_sesiones(config, window, WM_APP + 2));
    peer = accept(listener, nullptr, nullptr);
    closesocket(listener);
    const DWORD timeout = 3000;
    CHECK(setsockopt(peer, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeout), sizeof timeout) == 0);
    kr_msg_hello hello{};
    expect(KR_FRAME_HELLO, hello, kr_msg_decode_hello);
    transmit(KR_FRAME_WELCOME, kr_msg_welcome{localCode, 20}, kr_msg_encode_welcome);
    wait_until([] { return leer_sesion().relay == EstadoRelay::Conectado; });

    struct SessionCase { uint32_t platform, permissions; };
    const SessionCase cases[] = {{KR_PLATFORM_ANDROID, 1}, {KR_PLATFORM_ANDROID, 7},
                                 {KR_PLATFORM_UNSPECIFIED, 1}, {KR_PLATFORM_WINDOWS, 7}};
    for (const auto& session : cases) {
        const uint32_t permissions = session.permissions;
        CHECK(pedir_sesion(123456789, nullptr, 0));
        kr_msg_session_request request{};
        expect(KR_FRAME_SESSION_REQUEST, request, kr_msg_decode_session_request);
        CHECK(request.permissions == 7 && !request.access_proof_size);
        kr_msg_session_accept reply{};
        std::memcpy(reply.session_id, request.session_id, 16);
        reply.granted_permissions = permissions;
        reply.platform = session.platform;
        transmit(KR_FRAME_SESSION_ACCEPT, reply, kr_msg_encode_session_accept);
        wait_until([] { return leer_sesion().rol == Rol::Viendo; });
        CHECK(leer_sesion().platform == reply.platform);
        const uint32_t generation = leer_sesion().generation;
        kr_msg_input input{};
        if (session.platform == KR_PLATFORM_ANDROID) {
            AndroidText text;
            CHECK(!text.append(0xd83d, false, input) && text.append(0xde00, false, input));
        } else {
            input.kind = KR_INPUT_KEY_DOWN;
            input.key = 'X';
        }
        CHECK(!send_input(input, generation - 1));
        CHECK(send_input(input, generation) == (permissions == 7));
        if (session.platform == KR_PLATFORM_ANDROID) {
            android_navigation(VK_BROWSER_BACK, [&](kr_msg_input m) {
                const bool sent = send_input(m, generation);
                CHECK(sent == (permissions == 7));
                return sent;
            });
        }
        send_clipboard("prueba", generation);
        if (permissions == 7) {
            kr_msg_input event{};
            expect(KR_FRAME_INPUT, event, kr_msg_decode_input);
            CHECK(!std::memcmp(event.session_id, reply.session_id, 16));
            if (session.platform == KR_PLATFORM_ANDROID) {
                CHECK(event.kind == KR_INPUT_TEXT && !std::strcmp(event.text, "😀"));
                expect(KR_FRAME_INPUT, event, kr_msg_decode_input);
                CHECK(event.kind == KR_INPUT_KEY_DOWN && event.key == VK_BROWSER_BACK);
                expect(KR_FRAME_INPUT, event, kr_msg_decode_input);
                CHECK(event.kind == KR_INPUT_KEY_UP && event.key == VK_BROWSER_BACK);
            } else CHECK(event.kind == KR_INPUT_KEY_DOWN && event.key == 'X');
            kr_msg_clipboard clip{};
            expect(KR_FRAME_CLIPBOARD, clip, kr_msg_decode_clipboard);
            CHECK(clip.size == 6 && !std::memcmp(clip.session_id, reply.session_id, 16));
            clip.text = reinterpret_cast<const uint8_t*>("vuelta");
            transmit(KR_FRAME_CLIPBOARD, clip, kr_msg_encode_clipboard);
            std::string text;
            wait_until([&] { return take_clipboard(text, generation); });
            CHECK(text == "vuelta" && !take_clipboard(text, generation));
        }
        terminar_sesion();
        CHECK(leer_sesion().platform == KR_PLATFORM_UNSPECIFIED);
        kr_msg_close close{};
        expect(KR_FRAME_CLOSE, close, kr_msg_decode_close);
    }
    CHECK(pedir_sesion(localCode, testPassword, sizeof testPassword - 1));
    kr_msg_session_request request{};
    expect(KR_FRAME_SESSION_REQUEST, request, kr_msg_decode_session_request);
    CHECK(request.access_proof_size == 32 && !std::memcmp(request.access_proof, testProof, 32));
    kr_msg_session_reject reject{};
    std::memcpy(reject.session_id, request.session_id, 16);
    reject.reason = KR_REJECT_WRONG_PASSWORD;
    transmit(KR_FRAME_SESSION_REJECT, reject, kr_msg_encode_session_reject);
    wait_until([] { return leer_sesion().rol == Rol::Ninguno; });
    CHECK(leer_sesion().aviso == L"Contraseña incorrecta o bloqueada por intentos fallidos.");
    transmit(KR_FRAME_SESSION_REQUEST, request, kr_msg_encode_session_request);
    wait_until([] { return leer_sesion().rol == Rol::Preparando; });
    CHECK(leer_sesion().permisos == 7);
    terminar_sesion();
    expect(KR_FRAME_SESSION_REJECT, reject, kr_msg_decode_session_reject);
    for (int i = 0; i < 6; ++i) {
        request.access_proof[0] = i == 5 ? testProof[0] : static_cast<uint8_t>(testProof[0] ^ 1);
        transmit(KR_FRAME_SESSION_REQUEST, request, kr_msg_encode_session_request);
        expect(KR_FRAME_SESSION_REJECT, reject, kr_msg_decode_session_reject);
        CHECK(reject.reason == KR_REJECT_WRONG_PASSWORD);
    }
    request.access_proof_size = 0;
    transmit(KR_FRAME_SESSION_REQUEST, request, kr_msg_encode_session_request);
    wait_until([] { return leer_sesion().rol == Rol::Preguntado; });
    responder_solicitud(1, leer_sesion().generation);
    CHECK(leer_sesion().rol == Rol::Preparando && leer_sesion().permisos == 1);
    closesocket(peer);
    wait_until([] { return leer_sesion().rol == Rol::Ninguno; });
    detener_sesiones(2000);
    DestroyWindow(window);
}
}  // namespace

int main() {
    WSADATA wsa{};
    CHECK(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    CHECK(kr_access_proof(testPassword, sizeof testPassword - 1, localCode, testProof) == KR_OK);
    test_events();
    test_attempts();
    test_sessions();
    WSACleanup();
    std::printf("OK: entrada, bloqueo y sesiones en loopback con identidad de prueba\n");
}
