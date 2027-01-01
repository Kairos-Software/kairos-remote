// Pruebas Win32 sin tocar el escritorio ni el perfil real. Solo el servidor de prueba
// escucha en 127.0.0.1. La autorización se comprueba antes de arrancar la captura.
#include "sesion.h"
#include "transfer.h"
#include "installation.h"
#include "control.h"
#include "escala.h"
#include "flujo.h"
#include "reescalar.h"
#include "teclado_android.h"
#include "identidad.h"
#include "trabajador.h"
#include "tramas.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>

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

std::vector<std::wstring> pastedFiles;
volatile LONG simulateCopy = 0;
std::vector<std::wstring> test_read_files() {
    if (!InterlockedExchange(&simulateCopy, 0)) return {};
    return pastedFiles;
}
bool test_put_files(const std::vector<std::wstring>& paths) {
    pastedFiles = paths;
    return true;
}

bool benchmark = false;
volatile LONG privacyAvailable = 0;
bool test_privacy_available() { return InterlockedCompareExchange(&privacyAvailable, 0, 0) != 0; }
volatile LONG stillCapture = 0;
volatile LONG movingCapture = 0;  // entrada 041: imágenes que cambian, para el control de flujo
volatile LONG pasted = 0;
bool test_inject(const kr_msg_input& m) {
    if (m.kind == KR_INPUT_KEY_DOWN && m.key == 'V') InterlockedIncrement(&pasted);
    return true;
}
kr_status test_open(kr_capturer**) { return KR_OK; }
void test_close(kr_capturer*) {}
kr_status test_cursor(kr_capturer*, kr_cursor_state* state) {
    *state = {KR_CURSOR_IBEAM, 639, 359, 1};
    return KR_OK;
}
kr_status test_frame(kr_capturer*, kr_image* image) {
    if (InterlockedCompareExchange(&stillCapture, 0, 0)) {
        static const uint8_t still[64 * 64 * 4]{};
        *image = {still, 64, 64, 256};
        return KR_OK;
    }
    if (!benchmark && !InterlockedCompareExchange(&movingCapture, 0, 0)) return KR_NEED_MORE;
    static std::vector<uint32_t> pixels(1280 * 720);
    static unsigned frame = 0;
    for (unsigned y = 0; y < 720; ++y)
        for (unsigned x = 0; x < 1280; ++x)
            pixels[y * 1280 + x] = ((x + frame * 9) % 1280 < 220 ? 0x00bbffu :
                                     ((y / 32 + x / 80) % 2 ? 0x102040u : 0x304060u));
    ++frame;
    *image = {reinterpret_cast<const uint8_t*>(pixels.data()), 1280, 720, 5120};
    return KR_OK;
}

namespace fake {
DWORD sequence = 1;
HGLOBAL clipboardBlock = nullptr;
bool busy = false;
HWND owner = nullptr;
BOOL fakeAddClipboardFormatListener(HWND) { return FALSE; }  // ejercita la ruta de respaldo
BOOL fakeRemoveClipboardFormatListener(HWND) { return TRUE; }
DWORD fakeGetClipboardSequenceNumber() { return sequence; }
BOOL fakeOpenClipboard(HWND window) { if (busy) return FALSE; owner = window; return TRUE; }
BOOL fakeCloseClipboard() { return TRUE; }
HWND fakeGetClipboardOwner() { return owner; }
BOOL fakeEmptyClipboard() {
    if (clipboardBlock) GlobalFree(clipboardBlock);
    clipboardBlock = nullptr;
    return TRUE;
}
HANDLE fakeSetClipboardData(UINT format, HANDLE block) {
    CHECK(format == CF_UNICODETEXT);
    ++sequence;
    return clipboardBlock = block;
}
BOOL fakeIsClipboardFormatAvailable(UINT format) { return clipboardBlock && format == CF_UNICODETEXT; }
HANDLE fakeGetClipboardData(UINT) { return clipboardBlock; }
#define AddClipboardFormatListener fakeAddClipboardFormatListener
#define RemoveClipboardFormatListener fakeRemoveClipboardFormatListener
#define GetClipboardSequenceNumber fakeGetClipboardSequenceNumber
#define OpenClipboard fakeOpenClipboard
#define CloseClipboard fakeCloseClipboard
#define GetClipboardOwner fakeGetClipboardOwner
#define EmptyClipboard fakeEmptyClipboard
#define SetClipboardData fakeSetClipboardData
#define IsClipboardFormatAvailable fakeIsClipboardFormatAvailable
#define GetClipboardData fakeGetClipboardData
#include "clipboard.inc"
#undef AddClipboardFormatListener
#undef RemoveClipboardFormatListener
#undef GetClipboardSequenceNumber
#undef OpenClipboard
#undef CloseClipboard
#undef GetClipboardOwner
#undef EmptyClipboard
#undef SetClipboardData
#undef IsClipboardFormatAvailable
#undef GetClipboardData
}  // namespace fake

namespace {
void test_events() {
    for (const kr_frame_header& h : {kr_frame_header{KR_FRAME_INPUT, KR_MAX_INPUT_PAYLOAD + 1},
                                    kr_frame_header{KR_FRAME_MONITORS, KR_MAX_DESKTOP_PAYLOAD + 1},
                                    kr_frame_header{KR_FRAME_SYSTEM, KR_MAX_DESKTOP_PAYLOAD + 1},
                                    kr_frame_header{KR_FRAME_PRECHAT, KR_MAX_PRECHAT_PAYLOAD + 1},
                                    kr_frame_header{KR_FRAME_SETTINGS, KR_MAX_SETTINGS_PAYLOAD + 1},
                                    kr_frame_header{KR_FRAME_PRIVACY, KR_MAX_DESKTOP_PAYLOAD + 1},
                                    kr_frame_header{KR_FRAME_CHAT, KR_MAX_CHAT_PAYLOAD + 1},
                                    kr_frame_header{KR_FRAME_FILE, KR_MAX_FILE_PAYLOAD + 1},
                                    kr_frame_header{KR_FRAME_CLIPBOARD, KR_MAX_CLIPBOARD_PAYLOAD + 1}}) {
        uint8_t header[KR_FRAME_HEADER_SIZE];
        LectorTramas reader;
        CHECK(kr_frame_encode_header(&h, header, sizeof header) == KR_OK);
        CHECK(!reader.agregar(header, sizeof header) && reader.error());
    }
    {
        INPUT native[128]{};
        const kr_rect mainScreen{0, 0, 1920, 1080}, left{-1280, -80, 0, 944}, both{-1280, -80, 1920, 1080};
        kr_msg_input move{};
        move.kind = KR_INPUT_MOUSE_MOVE;
        move.x = 34567;
        move.y = 23456;
        CHECK(build_inputs(move, native, mainScreen, mainScreen) && native[0].mi.dx == 34567 && native[0].mi.dy == 23456);
        CHECK(build_inputs(move, native, both, both) && native[0].mi.dx == 34567 && native[0].mi.dy == 23456);
        CHECK(!build_inputs(move, native, left, mainScreen));
        move.x = move.y = 65535;
        CHECK(build_inputs(move, native, left, both) && native[0].mi.dx * 3200 / 65536 == 1279 &&
              native[0].mi.dy * 1160 / 65536 == 1023);
        move.x = move.y = 0;
        CHECK(build_inputs(move, native, mainScreen, both) && native[0].mi.dx * 3200 / 65536 == 1280 &&
              native[0].mi.dy * 1160 / 65536 == 80);
        CHECK(!privacy_expired(4999, 0) && privacy_expired(5000, 0) && privacy_expired(4999, 0xffffffffu));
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
          events[0].mi.dwFlags == (MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_MOVE | MOUSEEVENTF_VIRTUALDESK | MOUSEEVENTF_MIDDLEDOWN));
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

// Entrada 048: control de tasa con los acuses (flujo.h).
void test_control_tasa() {
    flujo::ControlTasa c;
    c.iniciar(8000, 1000, 0);
    CHECK(c.actual() == 8000 && c.plazoMs() == 220);
    // Red sana: 60 ms de ida y vuelta, 30 cuadros de 20 KB por segundo (4,8 Mb/s): no baja.
    uint32_t t = 0;
    uint64_t seq = 0;
    for (int i = 0; i < 30; ++i, t += 33) {
        c.enviado(seq, t, 20000);
        c.acuse(seq++, t + 60);
    }
    CHECK(c.evaluar(1000, 0) == 8000 && c.minimo() == 60 && c.cola() == 0 && c.entregado() >= 4700);
    CHECK(c.plazoMs() == 280);
    // Visor lento o red saturada: el retardo sube a 460 ms (cola de 400) y llegan ~2 Mb/s: baja a lo entregado.
    t = 1000;
    for (int i = 0; i < 12; ++i, t += 83) {
        c.enviado(seq, t, 20000);
        c.acuse(seq++, t + 460);
    }
    const uint32_t bajada = c.evaluar(2000, 600);
    std::printf("control de tasa: entregado %u kbps, cola %u ms, nueva %u kbps\n", c.entregado(), c.cola(), bajada);
    CHECK(c.cola() == 400 && bajada < 8000 && bajada >= 6800);  // nunca se derrumba de golpe: -15 % como mucho
    // Sigue saturada: va bajando, pero no por debajo del piso ni de lo entregado con margen.
    uint32_t tasa = bajada;
    for (int k = 0; k < 20; ++k) {
        t = 2000 + 1000 * k;
        for (int i = 0; i < 12; ++i, t += 83) {
            c.enviado(seq, t, 20000);
            c.acuse(seq++, t + 460);
        }
        tasa = c.evaluar(3000 + 1000 * k, 600);
    }
    CHECK(tasa >= 1000 && tasa <= 2400);
    // Vuelve a fluir: sube de a poco hasta la elegida.
    uint32_t antes = tasa;
    for (int k = 0; k < 40; ++k) {
        t = 23000 + 1000 * k;
        for (int i = 0; i < 30; ++i, t += 33) {
            c.enviado(seq, t, 5000);
            c.acuse(seq++, t + 60);
        }
        const uint32_t ahora = c.evaluar(24000 + 1000 * k, 0);
        CHECK(ahora >= antes);
        antes = ahora;
    }
    CHECK(antes == 8000);
    // Acuses repetidos, viejos o de algo nunca enviado no cuentan.
    c.acuse(seq + 10, t);
    c.acuse(3, t);
    CHECK(c.evaluar(t + 1000, 0) == 8000 && c.entregado() == 0);
    // Sin ningún acuse (pantalla quieta): no cambia.
    CHECK(c.evaluar(t + 2000, 0) == 8000);
}

// Entrada 048: escalador del visor (bilineal, SSE2 y C iguales).
void test_reescalar() {
    reescalar::Escalador e, c;
    std::vector<uint8_t> src(1920u * 1080u * 4u), a(1728u * 972u * 4u), b(a.size());
    for (uint32_t y = 0; y < 1080; ++y)
        for (uint32_t x = 0; x < 1920; ++x)
            for (int k = 0; k < 4; ++k)
                src[(static_cast<size_t>(y) * 1920 + x) * 4 + k] = static_cast<uint8_t>(k == 3 ? 255 : ((x / 3 + y / 5 + k) % 7) * 36);
    CHECK(e.achicar(src.data(), 1920, 1080, 7680, 1728, 972, a.data()));
    CHECK(c.achicar(src.data(), 1920, 1080, 7680, 1728, 972, b.data(), true));
    CHECK(a == b);
    bool opaco = true;
    for (size_t i = 3; i < a.size(); i += 4) opaco = opaco && a[i] == 255;
    CHECK(opaco);
    LARGE_INTEGER f, a0, a1;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&a0);
    for (int i = 0; i < 10; ++i) CHECK(e.achicar(src.data(), 1920, 1080, 7680, 1728, 972, a.data()));
    QueryPerformanceCounter(&a1);
    std::printf("visor: achicar 1920x1080 a 1728x972 %.1f ms por cuadro\n", (a1.QuadPart - a0.QuadPart) * 100.0 / f.QuadPart);
    // Un color parejo sigue parejo; reducir a menos de la mitad pasa por el promedio 2x2.
    std::vector<uint8_t> gris(64 * 40 * 4, 77), chico(20 * 12 * 4);
    CHECK(e.achicar(gris.data(), 64, 40, 256, 20, 12, chico.data()));
    bool parejo = true;
    for (auto v : chico) parejo = parejo && v == 77;
    CHECK(parejo);
    // Igual tamaño: copia exacta.
    std::vector<uint8_t> igual(src.size());
    CHECK(e.achicar(src.data(), 1920, 1080, 7680, 1920, 1080, igual.data()) && igual == src);
    // Inválidos.
    CHECK(!e.achicar(nullptr, 8, 8, 32, 4, 4, chico.data()));
    CHECK(!e.achicar(gris.data(), 64, 40, 255, 20, 12, chico.data()));  // stride corto
    CHECK(!e.achicar(gris.data(), 64, 40, 256, 65, 12, chico.data()));  // agrandar no
    CHECK(!e.achicar(gris.data(), 64, 40, 256, 0, 12, chico.data()));
}

// Entrada 046: escalado de la resolución (desde la 048 solo para pantallas muy grandes).
void test_escala() {
    uint32_t ow = 0, oh = 0;
    escala::medida(1920, 1080, 0, ow, oh);
    CHECK(ow == 1920 && oh == 1080);
    escala::medida(1920, 1080, 1, ow, oh);
    CHECK(ow == 1440 && oh == 810);
    escala::medida(1366, 768, 2, ow, oh);
    CHECK(ow == 682 && oh == 384);  // pares
    escala::medida(100, 70, 2, ow, oh);
    CHECK(ow == 64 && oh == 64);    // nunca menos de 64
    escala::medida(1920, 1080, 9, ow, oh);
    CHECK(ow == 960 && oh == 540);  // nivel fuera de rango: el más chico

    // Promedio de área: un tablero 2x2 de blanco y negro achicado a la mitad da gris parejo, y un
    // degradado conserva sus extremos.
    std::vector<uint8_t> tablero(8 * 8 * 4), out;
    for (uint32_t y = 0; y < 8; ++y)
        for (uint32_t x = 0; x < 8; ++x)
            for (int k = 0; k < 4; ++k) tablero[(y * 8 + x) * 4 + k] = ((x + y) % 2) ? 255 : 0;
    CHECK(escala::achicar(tablero.data(), 8, 8, 32, 4, 4, out) && out.size() == 4 * 4 * 4);
    bool parejo = true;
    for (auto v : out) parejo = parejo && (v == 127 || v == 128);
    CHECK(parejo);
    std::vector<uint8_t> degradado(256 * 2 * 4);
    for (uint32_t x = 0; x < 256; ++x)
        for (uint32_t y = 0; y < 2; ++y)
            for (int k = 0; k < 4; ++k) degradado[(y * 256 + x) * 4 + k] = static_cast<uint8_t>(x);
    CHECK(escala::achicar(degradado.data(), 256, 2, 1024, 192, 2, out));
    CHECK(out[0] <= 1 && out[191 * 4] >= 253);  // extremos conservados al 75 %
    // Con relleno al final de cada fila (stride mayor que el ancho).
    std::vector<uint8_t> relleno(4 * 40, 200);
    CHECK(escala::achicar(relleno.data(), 4, 4, 40, 2, 2, out) && out[0] == 200 && out[15] == 200);
    // Argumentos inválidos.
    CHECK(!escala::achicar(nullptr, 8, 8, 32, 4, 4, out));
    CHECK(!escala::achicar(tablero.data(), 8, 8, 31, 4, 4, out));   // stride corto
    CHECK(!escala::achicar(tablero.data(), 8, 8, 32, 9, 4, out));   // agrandar no
    CHECK(!escala::achicar(tablero.data(), 8, 8, 32, 0, 4, out));

    {  // costo por cuadro a 1920x1080 (se informa; con red lenta los FPS ya son bajos)
        std::vector<uint8_t> grande(1920u * 1080u * 4u, 90);
        LARGE_INTEGER f, a0, a1;
        QueryPerformanceFrequency(&f);
        QueryPerformanceCounter(&a0);
        CHECK(escala::achicar(grande.data(), 1920, 1080, 7680, 1440, 810, out));
        QueryPerformanceCounter(&a1);
        const double ms75 = (a1.QuadPart - a0.QuadPart) * 1000.0 / f.QuadPart;
        QueryPerformanceCounter(&a0);
        CHECK(escala::achicar(grande.data(), 1920, 1080, 7680, 960, 540, out));
        QueryPerformanceCounter(&a1);
        std::printf("achicar 1920x1080: %.1f ms al 75 %%, %.1f ms al 50 %%\n", ms75,
                    (a1.QuadPart - a0.QuadPart) * 1000.0 / f.QuadPart);
    }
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
template<class Condition> void wait_until_at(Condition ok, int line) {
    for (int i = 0; i < 2000; ++i) {
        if (ok()) return;
        Sleep(5);
    }
    std::printf("tiempo agotado esperando en la linea %d\n", line);
    CHECK(false);
}
#define wait_until(cond) wait_until_at(cond, __LINE__)

// Lee una trama completa o devuelve false si no llega ninguna en el plazo.
bool read_frame(DWORD timeout_ms, uint8_t& type, std::vector<uint8_t>& body) {
    fd_set set;
    FD_ZERO(&set);
    FD_SET(peer, &set);
    timeval tv{static_cast<long>(timeout_ms / 1000), static_cast<long>(timeout_ms % 1000) * 1000};
    if (select(0, &set, nullptr, nullptr, &tv) != 1) return false;
    uint8_t header[KR_FRAME_HEADER_SIZE];
    receive(header, sizeof header);
    kr_frame_header h{};
    CHECK(kr_frame_decode_header(header, sizeof header, &h) == KR_OK);
    type = static_cast<uint8_t>(h.type);
    body.resize(h.payload_length);
    if (h.payload_length) receive(body.data(), body.size());
    return true;
}

// El hilo real envía el temporal por la conexión de prueba. El técnico confirma video
// con el bloque pendiente, sin esperar la respuesta del par a la transferencia.
void test_file_worker() {
    CHECK(pedir_sesion(123456789, nullptr, 0));
    kr_msg_session_request request{};
    expect(KR_FRAME_SESSION_REQUEST, request, kr_msg_decode_session_request);
    kr_msg_session_accept reply{};
    std::memcpy(reply.session_id, request.session_id, 16);
    reply.granted_permissions = 15;
    reply.features = KR_FEATURES_KNOWN;
    transmit(KR_FRAME_SESSION_ACCEPT, reply, kr_msg_encode_session_accept);
    wait_until([] { return files_allowed(leer_sesion()); });
    const uint32_t generation = leer_sesion().generation;
    wchar_t tmp[MAX_PATH]{}, path[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH, tmp) && GetTempFileNameW(tmp, L"k51", 0, path));
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    DWORD n = 0;
    CHECK(h != INVALID_HANDLE_VALUE && WriteFile(h, "abc", 3, &n, nullptr) && n == 3);
    CloseHandle(h);
    CHECK(!send_files({path}, generation - 1));
    CHECK(send_files({path}, generation));
    kr_msg_file msg{};
    expect(KR_FRAME_FILE, msg, kr_msg_decode_file);
    CHECK(msg.op == KR_FILE_BEGIN && msg.offset == 3 && msg.id == 1);
    kr_msg_file ack{};
    std::memcpy(ack.session_id, reply.session_id, 16);
    ack.op = KR_FILE_ACK;
    ack.id = 1;
    transmit(KR_FRAME_FILE, ack, kr_msg_encode_file);
    expect(KR_FRAME_FILE, msg, kr_msg_decode_file);
    CHECK(msg.op == KR_FILE_DATA && !msg.offset && msg.size == 3);
    video_shown(91, generation);
    kr_msg_video_ack video{};
    expect(KR_FRAME_VIDEO_ACK, video, kr_msg_decode_video_ack);
    CHECK(video.sequence == 91);
    ack.offset = 3;
    transmit(KR_FRAME_FILE, ack, kr_msg_encode_file);
    expect(KR_FRAME_FILE, msg, kr_msg_decode_file);
    CHECK(msg.op == KR_FILE_END && msg.size == 32);
    ack.op = KR_FILE_DONE;
    ack.offset = 0;
    transmit(KR_FRAME_FILE, ack, kr_msg_encode_file);
    transfer::Progress sending, receiving;
    wait_until([&] { return file_progress(sending, receiving, generation) && sending.complete; });
    CHECK(DeleteFileW(path));
    CHECK(!manager_request(generation - 1, {17, KR_FILE_LIST, true, L"C:\\", {}}));
    CHECK(manager_request(generation, {17, KR_FILE_LIST, true, L"C:\\", {}}));
    expect(KR_FRAME_FILE, msg, kr_msg_decode_file);
    CHECK(msg.op == KR_FILE_LIST && msg.id == 17 && msg.path_size == 3);
    const uint8_t empty[] = {1};
    ack.id = 17;
    ack.op = KR_FILE_PAGE;
    ack.data = empty;
    ack.size = sizeof empty;
    transmit(KR_FRAME_FILE, ack, kr_msg_encode_file);
    transfer::Reply listed;
    wait_until([&] { return manager_reply(generation, listed); });
    CHECK(listed.id == 17 && listed.listing.finished && listed.listing.rows.empty());
    terminar_sesion(leer_sesion().generation);
    kr_msg_close close{};
    expect(KR_FRAME_CLOSE, close, kr_msg_decode_close);
    FinishedSession ended;
    CHECK(take_finished(ended));
}

// Sin ganchos ni acciones de sistema reales en el binario de prueba.
void test_desktop_sharing(kr_msg_session_request request) {
    request.features = KR_FEATURE_MONITORS | KR_FEATURE_SYSTEM | KR_FEATURE_PRIVACY;
    for (uint32_t rights : {1u, 3u}) {
        request.session_id[0] ^= static_cast<uint8_t>(rights);
        transmit(KR_FRAME_SESSION_REQUEST, request, kr_msg_encode_session_request);
        wait_until([] { return leer_sesion().rol == Rol::Preguntado; });
        responder_solicitud(rights, leer_sesion().generation);
        start_sharing(leer_sesion().generation);
        kr_msg_session_accept grant{};
        expect(KR_FRAME_SESSION_ACCEPT, grant, kr_msg_decode_session_accept);
        auto read = [](uint8_t type, uint32_t op) {
            kr_msg_desktop result{};
            std::printf("escritorio: esperando trama %u, operación %u\n", static_cast<unsigned>(type), op);
            expect(type, result, [type](const uint8_t* data, size_t size, kr_msg_desktop* m) {
                return kr_msg_decode_desktop(type, data, size, m);
            });
            CHECK(result.op == op);
            return result;
        };
        const auto list = read(KR_FRAME_MONITORS, KR_MONITOR_LIST);
        CHECK(list.count == 2 && list.selected == 1 && list.monitors[1].left == -1280);
        auto command = [&](uint8_t type, uint32_t op, uint32_t index = 0, uint32_t revision = 0) {
            kr_msg_desktop m{};
            std::memcpy(m.session_id, grant.session_id, 16);
            m.op = op;
            m.selected = index;
            m.revision = revision;
            transmit(type, m, [type](const kr_msg_desktop* cmd, uint8_t* buf, size_t size, size_t* n) {
                return kr_msg_encode_desktop(type, cmd, buf, size, n);
            });
        };
        command(KR_FRAME_SYSTEM, KR_SYSTEM_LOCK);
        command(KR_FRAME_SYSTEM, KR_SYSTEM_LOGOFF);
        command(KR_FRAME_PRIVACY, KR_PRIVACY_ENABLE);
        if (rights & KR_PERM_CONTROL) {
            read(KR_FRAME_SYSTEM, KR_SYSTEM_FAILED);
            read(KR_FRAME_SYSTEM, KR_SYSTEM_FAILED);
            read(KR_FRAME_PRIVACY, KR_PRIVACY_UNAVAILABLE);
            InterlockedExchange(&privacyAvailable, 1);
            command(KR_FRAME_PRIVACY, KR_PRIVACY_ENABLE);
            read(KR_FRAME_PRIVACY, KR_PRIVACY_ON);
            command(KR_FRAME_PRIVACY, KR_PRIVACY_KEEPALIVE);
            const DWORD start = GetTickCount();
            uint8_t type = 0;
            std::vector<uint8_t> body;
            CHECK(read_frame(6500, type, body) && type == KR_FRAME_PRIVACY);
            kr_msg_desktop off{};
            CHECK(kr_msg_decode_desktop(type, body.data(), body.size(), &off) == KR_OK && off.op == KR_PRIVACY_OFF);
            const DWORD elapsed = GetTickCount() - start;
            CHECK(elapsed >= 4900 && elapsed <= 6500);
            std::printf("privacidad simulada: apagada tras %lu ms sin datos del técnico\n", elapsed);
            command(KR_FRAME_PRIVACY, KR_PRIVACY_ENABLE);
            read(KR_FRAME_PRIVACY, KR_PRIVACY_ON);
            command(KR_FRAME_PRIVACY, KR_PRIVACY_DISABLE);
            read(KR_FRAME_PRIVACY, KR_PRIVACY_OFF);
            InterlockedExchange(&privacyAvailable, 0);
            CHECK(update_session_options({true, 30, 4000, false, false}));
            read(KR_FRAME_PRIVACY, KR_PRIVACY_DENIED);
            command(KR_FRAME_PRIVACY, KR_PRIVACY_ENABLE);
            read(KR_FRAME_PRIVACY, KR_PRIVACY_DENIED);
        }
        // Si se reenviaron acciones sin permiso, la próxima trama no será la lista esperada.
        command(KR_FRAME_MONITORS, KR_MONITOR_SELECT, 3, list.revision);
        command(KR_FRAME_MONITORS, KR_MONITOR_SELECT, 2, list.revision);
        CHECK(read(KR_FRAME_MONITORS, KR_MONITOR_LIST).selected == 2);
        displays_changed();
        const auto updated = read(KR_FRAME_MONITORS, KR_MONITOR_LIST);
        CHECK(updated.revision != list.revision && updated.selected == 1);
        command(KR_FRAME_MONITORS, KR_MONITOR_SELECT, 2, list.revision);
        command(KR_FRAME_MONITORS, KR_MONITOR_SELECT, 0, updated.revision);
        CHECK(read(KR_FRAME_MONITORS, KR_MONITOR_LIST).selected == 0);
        if (rights == 1) {
            // La misma imagen estática y el mismo tamaño también deben arrancar con clave al cambiar.
            InterlockedExchange(&stillCapture, 1);
            kr_msg_video first{};
            expect(KR_FRAME_VIDEO, first, kr_msg_decode_video);
            CHECK(first.keyframe);
            command(KR_FRAME_MONITORS, KR_MONITOR_SELECT, 1, updated.revision);
            uint8_t type = 0;
            std::vector<uint8_t> body;
            do {
                CHECK(read_frame(1500, type, body));
            } while (type == KR_FRAME_VIDEO);
            CHECK(type == KR_FRAME_MONITORS);
            kr_msg_video next{};
            expect(KR_FRAME_VIDEO, next, kr_msg_decode_video);
            CHECK(next.keyframe && next.sequence > first.sequence);
            InterlockedExchange(&stillCapture, 0);
        }
        terminar_sesion(leer_sesion().generation);
        kr_msg_close close{};
        expect(KR_FRAME_CLOSE, close, kr_msg_decode_close);
        CHECK(update_session_options({true, 30, 4000}));
    }
}

// Entrada 048: con poca tasa elegida la resolución ya no baja (en la 046 pasaba al 50 % y el texto quedaba
// ilegible): siempre la completa en pantallas normales.
void test_flow_scaling(kr_msg_session_request request) {
    CHECK(update_session_options({true, 30, 1000}));
    request.features = KR_FEATURE_FLOW;
    request.session_id[0] ^= 0x46;
    transmit(KR_FRAME_SESSION_REQUEST, request, kr_msg_encode_session_request);
    wait_until([] { return leer_sesion().rol == Rol::Preguntado; });
    responder_solicitud(1, leer_sesion().generation);
    InterlockedExchange(&movingCapture, 1);
    start_sharing(leer_sesion().generation);
    kr_msg_session_accept grant{};
    expect(KR_FRAME_SESSION_ACCEPT, grant, kr_msg_decode_session_accept);
    uint8_t type = 0;
    std::vector<uint8_t> body;
    uint32_t first = 0, smallest = 0;
    const DWORD inicio = GetTickCount();
    unsigned cuadros = 0;
    while (GetTickCount() - inicio < 1800 && read_frame(600, type, body)) {
        if (type != KR_FRAME_VIDEO) continue;
        kr_msg_video v{};
        CHECK(kr_msg_decode_video(body.data(), body.size(), &v) == KR_OK);
        if (!first) first = v.width;
        if (!smallest || v.width < smallest) smallest = v.width;
        ++cuadros;
        kr_msg_video_ack acuse{};
        std::memcpy(acuse.session_id, request.session_id, 16);
        acuse.sequence = v.sequence;
        transmit(KR_FRAME_VIDEO_ACK, acuse, kr_msg_encode_video_ack);
    }
    std::printf("resolución con 1 Mb/s: primer cuadro %u px, mínimo %u px en %u cuadros\n", first, smallest, cuadros);
    CHECK(first == 1280 && smallest == 1280 && cuadros >= 10);
    InterlockedExchange(&movingCapture, 0);
    terminar_sesion(leer_sesion().generation);
    for (;;) {
        CHECK(read_frame(2000, type, body));
        if (type == KR_FRAME_CLOSE || type == 0) break;
    }
    CHECK(update_session_options({true, 30, 4000}));
}

// Entrada 041, equipo asistido: con flujo, como mucho 2 VIDEO sin acuse, el puntero aparte y
// la imagen sigue apenas llega el acuse.
void test_flow_sharing(kr_msg_session_request request) {
    request.features = KR_FEATURE_FLOW;
    request.session_id[0] ^= 0x41;
    transmit(KR_FRAME_SESSION_REQUEST, request, kr_msg_encode_session_request);
    wait_until([] { return leer_sesion().rol == Rol::Preguntado; });
    responder_solicitud(1, leer_sesion().generation);
    InterlockedExchange(&movingCapture, 1);
    start_sharing(leer_sesion().generation);
    kr_msg_session_accept grant{};
    expect(KR_FRAME_SESSION_ACCEPT, grant, kr_msg_decode_session_accept);
    CHECK(grant.features == KR_FEATURE_FLOW && leer_sesion().flujo);
    unsigned videos = 0, cursores = 0;
    uint64_t ultimo = 0;
    uint8_t type = 0;
    std::vector<uint8_t> body;
    const DWORD inicio = GetTickCount();
    while (GetTickCount() - inicio < 700 && read_frame(400, type, body)) {
        if (type == KR_FRAME_VIDEO) {
            kr_msg_video v{};
            CHECK(kr_msg_decode_video(body.data(), body.size(), &v) == KR_OK && v.width == 1280);
            ultimo = v.sequence;
            ++videos;
        } else if (type == KR_FRAME_CURSOR) {
            kr_msg_cursor c{};
            CHECK(kr_msg_decode_cursor(body.data(), body.size(), &c) == KR_OK);
            CHECK(c.shape == KR_CURSOR_IBEAM && c.visible == 1 && c.x == static_cast<uint32_t>(MulDiv(639, 65535, 1279)) &&
                  c.y == static_cast<uint32_t>(MulDiv(359, 65535, 719)));
            ++cursores;
        } else CHECK(false);
    }
    std::printf("flujo: %u VIDEO sin acuse en 700 ms, %u CURSOR\n", videos, cursores);
    // Entrada 044: en vuelo, entre 2 y 8 cuadros según la latencia (220 ms); nunca sin límite.
    CHECK(videos >= 2 && videos <= 8 && cursores == 1);  // el puntero quieto se envía una sola vez
    kr_msg_video_ack acuse{};
    std::memcpy(acuse.session_id, request.session_id, 16);
    acuse.sequence = ultimo;
    transmit(KR_FRAME_VIDEO_ACK, acuse, kr_msg_encode_video_ack);
    unsigned despues = 0;
    while (read_frame(500, type, body) && despues < 2)
        if (type == KR_FRAME_VIDEO) ++despues;
    CHECK(despues == 2);  // el acuse libera la ventana completa
    InterlockedExchange(&movingCapture, 0);
    terminar_sesion(leer_sesion().generation);
    for (;;) {  // descarta lo que quedaba en vuelo hasta el CLOSE
        CHECK(read_frame(2000, type, body));
        if (type == KR_FRAME_CLOSE || type == 0) break;
    }
}

void put_fake_text(const wchar_t* text, size_t bytes) {
    fake::fakeEmptyClipboard();
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    CHECK(memory);
    std::memcpy(GlobalLock(memory), text, bytes);
    GlobalUnlock(memory);
    fake::fakeSetClipboardData(CF_UNICODETEXT, memory);
}

void exchange_text(HWND window, const uint8_t* id, bool allowed) {
    const auto state = leer_sesion();
    // Entrada 044: lo que el técnico copió ANTES de conectarse también viaja al empezar.
    constexpr wchar_t before[] = L"960 833 734";
    const bool initial = allowed && state.rol == Rol::Viendo;
    if (initial) put_fake_text(before, sizeof before);
    fake::watchClipboard(window, state);
    CHECK(fake::clip.active == allowed);
    if (initial) {
        fake::syncClipboard(window);
        kr_msg_clipboard first{};
        uint8_t buf[512];
        receive(buf, KR_FRAME_HEADER_SIZE);
        kr_frame_header h{};
        CHECK(kr_frame_decode_header(buf, KR_FRAME_HEADER_SIZE, &h) == KR_OK && h.type == KR_FRAME_CLIPBOARD &&
              h.payload_length <= sizeof buf);
        receive(buf, h.payload_length);
        CHECK(kr_msg_decode_clipboard(buf, h.payload_length, &first) == KR_OK && first.size == 11 &&
              !std::memcmp(first.text, "960 833 734", 11));
        fake::syncClipboard(window);  // sin cambios: no se repite
    }
    constexpr wchar_t local[] = L"Acción 😀";
    constexpr char bytes[] = "Acción 😀";
    fake::fakeEmptyClipboard();
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, sizeof local);
    CHECK(memory);
    std::memcpy(GlobalLock(memory), local, sizeof local);
    GlobalUnlock(memory);
    fake::fakeSetClipboardData(CF_UNICODETEXT, memory);
    fake::syncClipboard(window);
    send_clipboard("sesión anterior", state.generation - 1);
    kr_msg_clipboard packet{};
    std::memcpy(packet.session_id, id, 16);
    if (allowed) {
        // La vista del texto decodificado solo es válida mientras viva la trama.
        uint8_t buf[512];
        receive(buf, KR_FRAME_HEADER_SIZE);
        kr_frame_header h{};
        CHECK(kr_frame_decode_header(buf, KR_FRAME_HEADER_SIZE, &h) == KR_OK &&
              h.type == KR_FRAME_CLIPBOARD && h.payload_length <= sizeof buf);
        receive(buf, h.payload_length);
        CHECK(kr_msg_decode_clipboard(buf, h.payload_length, &packet) == KR_OK);
        CHECK(!std::memcmp(packet.session_id, id, 16) && packet.size == sizeof bytes - 1);
        CHECK(!std::memcmp(packet.text, bytes, packet.size));
    }
    constexpr char reply[] = "Ñandú 🐧";
    packet.text = reinterpret_cast<const uint8_t*>(reply);
    packet.size = sizeof reply - 1;
    transmit(KR_FRAME_CLIPBOARD, packet, kr_msg_encode_clipboard);
    const bool assisted = state.rol == Rol::Compartiendo;
    if (assisted) {
        InterlockedExchange(&pasted, 0);
        kr_msg_input paste{};
        std::memcpy(paste.session_id, id, 16);
        paste.kind = KR_INPUT_KEY_DOWN;
        paste.key = 'V';
        transmit(KR_FRAME_INPUT, paste, kr_msg_encode_input);
        paste.kind = KR_INPUT_KEY_UP;
        transmit(KR_FRAME_INPUT, paste, kr_msg_encode_input);
    }
    if (allowed) {
        fake::busy = true;
        wait_until([&] { fake::receiveClipboard(window); return fake::clip.writing; });
        CHECK(fake::clip.retries && fake::clip.pending == reply);
        if (assisted) {
            Sleep(60);
            CHECK(!InterlockedCompareExchange(&pasted, 0, 0));
        }
        fake::busy = false;
        fake::syncClipboard(window);
        if (assisted) {
            wait_until([] { return InterlockedCompareExchange(&pasted, 0, 0) >= 1; });
            Sleep(50);
            const LONG veces = InterlockedCompareExchange(&pasted, 0, 0);
            if (veces != 1) std::printf("Ctrl+V aplicado %ld veces\n", veces);
            CHECK(veces == 1);
        }
        CHECK(!fake::clip.writing && fake::clipboardBlock);
        CHECK(!wcscmp(static_cast<wchar_t*>(GlobalLock(fake::clipboardBlock)), L"Ñandú 🐧"));
        GlobalUnlock(fake::clipboardBlock);
        fake::syncClipboard(window);  // el siguiente mensaje debe ser CLOSE, sin eco
    } else {
        send_clipboard(bytes, state.generation);
        std::string ignored;
        CHECK(!take_clipboard(ignored, state.generation));
    }
    fake::watchClipboard(window, {});
    fake::fakeEmptyClipboard();
}

// Dos sesiones del mismo proceso hacen de extremos. El relay de prueba cambia únicamente
// el identificador de sesión. Los archivos y las tramas son reales, el portapapeles es simulado.
void test_clip_worker() {
    const auto tech = pedir_sesion(123456789, nullptr, 0);
    kr_msg_session_request request{};
    expect(KR_FRAME_SESSION_REQUEST, request, kr_msg_decode_session_request);
    auto incoming = request;
    incoming.target_code = localCode;
    incoming.features = KR_FEATURE_FILES | KR_FEATURE_FILEMANAGER | KR_FEATURE_CLIPFILES;
    incoming.session_id[0] ^= 1;
    transmit(KR_FRAME_SESSION_REQUEST, incoming, kr_msg_encode_session_request);
    wait_until([] { return leer_sesiones().size() == 2; });
    const auto host = leer_sesiones().back().generation;
    responder_solicitud(15, host);
    start_sharing(host);
    kr_msg_session_accept accepted{};
    expect(KR_FRAME_SESSION_ACCEPT, accepted, kr_msg_decode_session_accept);
    CHECK(accepted.features == incoming.features);
    std::memcpy(accepted.session_id, request.session_id, 16);
    transmit(KR_FRAME_SESSION_ACCEPT, accepted, kr_msg_encode_session_accept);
    EstadoSesion state;
    wait_until([&] { return leer_sesion(tech, state) && clipfiles_allowed(state); });

    wchar_t tmp[MAX_PATH]{}, source[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH, tmp) && GetTempFileNameW(tmp, L"k57", 0, source));
    HANDLE file = CreateFileW(source, GENERIC_WRITE, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    DWORD count = 0;
    CHECK(file != INVALID_HANDLE_VALUE && WriteFile(file, "clip", 4, &count, nullptr) && count == 4);
    CloseHandle(file);
    std::wstring remote;
    auto forward = [&](uint32_t op) {
        uint8_t type = 0;
        std::vector<uint8_t> body;
        CHECK(read_frame(5000, type, body) && type == KR_FRAME_FILE);
        kr_msg_file msg{};
        CHECK(kr_msg_decode_file(body.data(), body.size(), &msg) == KR_OK && msg.op == op);
        const bool fromTech = !std::memcmp(msg.session_id, request.session_id, 16);
        if (op == KR_FILE_CLIPPATH) remote = transfer::wide(msg.path, msg.path_size);
        if (op == KR_FILE_CLIPSET) CHECK(transfer::wide(msg.path, msg.path_size) == remote);
        if (op == KR_FILE_RESULT) CHECK(!msg.size);
        std::memcpy(msg.session_id, fromTech ? incoming.session_id : request.session_id, 16);
        transmit(KR_FRAME_FILE, msg, kr_msg_encode_file);
    };
    kr_msg_input click{};
    click.button = 1;
    click.x = 4200;
    click.y = 5100;
    CHECK(!paste_files(host, {source}) && !paste_files(tech, {}));
    CHECK(paste_files(tech, {source}, &click));
    forward(KR_FILE_CLIPDIR);
    CHECK(manager_request(tech, {77, KR_FILE_LIST, true, L"C:\\", {}}));
    for (auto op : {KR_FILE_CLIPPATH, KR_FILE_BEGIN, KR_FILE_ACK, KR_FILE_DATA, KR_FILE_ACK,
                    KR_FILE_END, KR_FILE_DONE, KR_FILE_RELEASE, KR_FILE_CLIPSET, KR_FILE_RESULT}) forward(op);
    const uint32_t keys[] = {0, 0, VK_CONTROL, 'V', 'V', VK_CONTROL};
    size_t keyIndex = 0;
    for (auto kind : {KR_INPUT_MOUSE_DOWN, KR_INPUT_MOUSE_UP, KR_INPUT_KEY_DOWN, KR_INPUT_KEY_DOWN,
                      KR_INPUT_KEY_UP, KR_INPUT_KEY_UP}) {
        kr_msg_input event{};
        expect(KR_FRAME_INPUT, event, kr_msg_decode_input);
        CHECK(event.kind == static_cast<uint32_t>(kind));
        if (event.button) CHECK(event.x == click.x && event.y == click.y && event.button == 1);
        CHECK(event.key == keys[keyIndex++]);
    }
    CHECK(pastedFiles.size() == 1 && transfer::parentOf(pastedFiles.front()) == remote);
    const auto offered = transfer::utf8(pastedFiles.front());
    kr_msg_file offer{};
    std::memcpy(offer.session_id, request.session_id, 16);
    offer.id = 5;
    offer.op = KR_FILE_CLIPOFFER;
    offer.data = reinterpret_cast<const uint8_t*>(offered.data());
    offer.size = offered.size();
    // El listado ya está en curso. El copiador debe esperar a que vuelva PAGE.
    kr_msg_file list{};
    expect(KR_FRAME_FILE, list, kr_msg_decode_file);
    CHECK(list.id == 77 && list.op == KR_FILE_LIST);
    InterlockedExchange(&simulateCopy, 1);
    forward(KR_FILE_CLIPOFFER);
    wait_until([&] { return leer_sesion(tech, state) && state.clipFiles.text == L"Esperando al gestor de archivos"; });
    const uint8_t empty[] = {1};
    kr_msg_file page{};
    std::memcpy(page.session_id, request.session_id, 16);
    page.id = 77;
    page.op = KR_FILE_PAGE;
    page.data = empty;
    page.size = sizeof empty;
    transmit(KR_FRAME_FILE, page, kr_msg_encode_file);
    for (auto op : {KR_FILE_GET, KR_FILE_BEGIN, KR_FILE_ACK, KR_FILE_DATA, KR_FILE_ACK,
                    KR_FILE_END, KR_FILE_DONE, KR_FILE_RESULT, KR_FILE_RELEASE}) forward(op);
    wait_until([&] { return leer_sesion(tech, state) && state.clipFiles.text == L"Listo para pegar"; });
    transfer::Reply reply;
    CHECK(manager_reply(tech, reply) && reply.id == 77 && !manager_reply(tech, reply));
    CHECK(pastedFiles.size() == 1);
    const auto local = transfer::parentOf(pastedFiles.front());
    CHECK(local != remote);
    file = CreateFileW(pastedFiles.front().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    char bytes[4]{};
    CHECK(file != INVALID_HANDLE_VALUE && ReadFile(file, bytes, 4, &count, nullptr) && count == 4 &&
          !std::memcmp(bytes, "clip", 4));
    CloseHandle(file);
    offer.offset = 1;
    transmit(KR_FRAME_FILE, offer, kr_msg_encode_file);
    for (auto op : {KR_FILE_GET, KR_FILE_BEGIN, KR_FILE_ACK, KR_FILE_DATA, KR_FILE_ACK,
                    KR_FILE_END, KR_FILE_DONE, KR_FILE_RESULT, KR_FILE_RELEASE}) forward(op);
    wait_until([&] { return leer_sesion(tech, state) && state.clipFiles.text == L"Listo para pegar · selección parcial"; });
    CHECK(transfer::parentOf(pastedFiles.front()) != local);
    CHECK(paste_files(tech, {source}));
    forward(KR_FILE_CLIPDIR);
    forward(KR_FILE_CLIPPATH);
    forward(KR_FILE_BEGIN);
    // Retener ACK hasta cancelar con el archivo abierto en los dos extremos.
    kr_msg_file ack{};
    expect(KR_FRAME_FILE, ack, kr_msg_decode_file);
    CHECK(ack.op == KR_FILE_ACK);
    cancel_paste(tech);
    forward(KR_FILE_CANCEL);
    forward(KR_FILE_RELEASE);
    kr_msg_file cancelled{};
    expect(KR_FRAME_FILE, cancelled, kr_msg_decode_file);
    CHECK(cancelled.op == KR_FILE_RESULT && cancelled.size);
    wait_until([&] { return leer_sesion(tech, state) && state.clipFiles.text == L"Copia cancelada"; });
    CHECK(DeleteFileW(source));
    for (auto generation : {tech, host}) {
        terminar_sesion(generation);
        kr_msg_close closed{};
        expect(KR_FRAME_CLOSE, closed, kr_msg_decode_close);
    }
    FinishedSession ended;
    CHECK(take_finished(ended) && ended.generation == tech);
    wait_until([&] { return GetFileAttributesW(local.c_str()) == INVALID_FILE_ATTRIBUTES &&
                            GetFileAttributesW(remote.c_str()) == INVALID_FILE_ATTRIBUTES; });
    std::printf("057: subida, CLIPSET, clic, pegado, espera, oferta, descarga, cancelación y limpieza OK\n");
}

// El asistido autorizado crea una carpeta de prueba sin publicar progreso de 051 ni abrir un gestor.
void test_manager_receiver(kr_msg_session_request request) {
    request.features = KR_FEATURE_FILES | KR_FEATURE_FILEMANAGER;
    request.permissions = KR_PERM_VIEW | KR_PERM_FILES;
    request.session_id[1] ^= 42;
    transmit(KR_FRAME_SESSION_REQUEST, request, kr_msg_encode_session_request);
    wait_until([] { return leer_sesion().rol == Rol::Preguntado; });
    const auto generation = leer_sesion().generation;
    responder_solicitud(request.permissions, generation);
    start_sharing(generation);
    kr_msg_session_accept accepted{};
    expect(KR_FRAME_SESSION_ACCEPT, accepted, kr_msg_decode_session_accept);
    CHECK(manager_allowed(leer_sesion()) && !manager_request(generation, {1, KR_FILE_LIST, true, {}, {}}));
    wchar_t tmp[MAX_PATH]{}, path[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH, tmp) && GetTempFileNameW(tmp, L"k55", 0, path));
    CHECK(DeleteFileW(path) && CreateDirectoryW(path, nullptr));
    const auto folder = transfer::utf8(path);
    kr_msg_file dir{};
    std::memcpy(dir.session_id, accepted.session_id, sizeof dir.session_id);
    dir.id = 1;
    dir.op = KR_FILE_DIR;
    dir.path = reinterpret_cast<const uint8_t*>(folder.data());
    dir.path_size = folder.size();
    dir.data = reinterpret_cast<const uint8_t*>("proyecto");
    dir.size = 8;
    dir.job = 21;
    transmit(KR_FRAME_FILE, dir, kr_msg_encode_file);
    kr_msg_file response{};
    expect(KR_FRAME_FILE, response, kr_msg_decode_file);
    CHECK(response.op == KR_FILE_DONE && response.id == dir.id);
    kr_msg_file command{};
    std::memcpy(command.session_id, accepted.session_id, sizeof command.session_id);
    command.id = dir.job;
    command.op = KR_FILE_RELEASE;
    transmit(KR_FRAME_FILE, command, kr_msg_encode_file);
    command.id++;
    command.op = KR_FILE_LIST;
    command.path = dir.path;
    command.path_size = dir.path_size;
    transmit(KR_FRAME_FILE, command, kr_msg_encode_file);
    expect(KR_FRAME_FILE, response, kr_msg_decode_file);
    CHECK(response.op == KR_FILE_PAGE && response.id == command.id && response.size > 1);
    transfer::Progress out, in;
    CHECK(file_progress(out, in, generation) && in.status.empty() && out.status.empty());
    CHECK(RemoveDirectoryW(transfer::join(path, L"proyecto").c_str()) && RemoveDirectoryW(path));
    terminar_sesion(generation);
    kr_msg_close closed{};
    expect(KR_FRAME_CLOSE, closed, kr_msg_decode_close);
}

void test_two_technicians(kr_msg_session_request request) {
    request.features = KR_FEATURE_PRIVACY;
    request.permissions = KR_PERM_VIEW | KR_PERM_CONTROL;
    InterlockedExchange(&privacyAvailable, 1);
    kr_msg_session_accept grants[2]{};
    uint32_t ids[2]{};
    for (size_t i = 0; i < 2; ++i) {
        request.session_id[1] = static_cast<uint8_t>(i + 1);
        transmit(KR_FRAME_SESSION_REQUEST, request, kr_msg_encode_session_request);
        wait_until([&] { return leer_sesiones().size() == i + 1; });
        ids[i] = leer_sesiones().back().generation;
        responder_solicitud(3, ids[i]);
        start_sharing(ids[i]);
        expect(KR_FRAME_SESSION_ACCEPT, grants[i], kr_msg_decode_session_accept);
        CHECK(!std::memcmp(grants[i].session_id, request.session_id, 16));
        kr_msg_desktop m{};
        std::memcpy(m.session_id, grants[i].session_id, 16);
        m.op = KR_PRIVACY_ENABLE;
        transmit(KR_FRAME_PRIVACY, m, [](const kr_msg_desktop* cmd, uint8_t* buf, size_t size, size_t* n) {
            return kr_msg_encode_desktop(KR_FRAME_PRIVACY, cmd, buf, size, n);
        });
        expect(KR_FRAME_PRIVACY, m, [](const uint8_t* buf, size_t size, kr_msg_desktop* result) {
            return kr_msg_decode_desktop(KR_FRAME_PRIVACY, buf, size, result);
        });
        CHECK(m.op == KR_PRIVACY_ON && !std::memcmp(m.session_id, grants[i].session_id, 16));
    }
    CHECK(ids[0] != ids[1]);
    terminar_sesion(ids[0]);
    kr_msg_close closed{};
    expect(KR_FRAME_CLOSE, closed, kr_msg_decode_close);
    CHECK(!std::memcmp(closed.session_id, grants[0].session_id, 16));
    Sleep(120);
    EstadoSesion state;
    CHECK(!leer_sesion(ids[0], state) && leer_sesion(ids[1], state) && state.privacy == KR_PRIVACY_ON);
    terminar_sesion(ids[1]);
    expect(KR_FRAME_CLOSE, closed, kr_msg_decode_close);
    CHECK(!std::memcmp(closed.session_id, grants[1].session_id, 16));
    InterlockedExchange(&privacyAvailable, 0);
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
    CHECK(hello.capabilities == (KR_CAP_MULTI_SESSION | KR_CAP_PRECHAT));
    transmit(KR_FRAME_WELCOME, kr_msg_welcome{localCode, 20}, kr_msg_encode_welcome);
    wait_until([] { return leer_sesion().relay == EstadoRelay::Conectado; });

    {
        kr_msg_prechat m{}, received{};
        m.id[0] = 3;
        m.op = KR_PRE_OPEN;
        m.peer = 123456789;
        strcpy_s(m.text, "hola");
        CHECK(send_prechat(m));
        expect(KR_FRAME_PRECHAT, received, kr_msg_decode_prechat);
        CHECK(received.peer == m.peer && received.id[0] == 3);
        received.op = KR_PRE_MESSAGE;
        strcpy_s(received.name, "CAJA");
        // 056: el emisor manda el nombre que eligió para el chat; la marca de verificado solo la pone el relay.
        received.verified = 1;
        CHECK(!send_prechat(received));
        received.verified = 0;
        CHECK(send_prechat(received));
        kr_msg_prechat named{};
        expect(KR_FRAME_PRECHAT, named, kr_msg_decode_prechat);
        CHECK(!strcmp(named.name, "CAJA") && !named.verified);
        received.verified = 1;  // como lo reenvía el relay
        transmit(KR_FRAME_PRECHAT, received, kr_msg_encode_prechat);
        wait_until([&] { return take_prechat(m); });
        CHECK(!strcmp(m.name,"CAJA") && m.verified == 1 && leer_sesiones().empty());
    }
    // Dos destinos y un pedido entrante comparten el socket. Respuestas en orden inverso.
    {
        const auto first = pedir_sesion(123456789, nullptr, 0);
        const auto second = pedir_sesion(987654321, nullptr, 0);
        CHECK(first && second && first != second && pedir_sesion(123456789, nullptr, 0) == first);
        CHECK(!pedir_sesion(1, nullptr, 0));
        kr_msg_session_request firstRequest{}, b{};
        expect(KR_FRAME_SESSION_REQUEST, firstRequest, kr_msg_decode_session_request);
        expect(KR_FRAME_SESSION_REQUEST, b, kr_msg_decode_session_request);
        CHECK(firstRequest.target_code == 123456789 && b.target_code == 987654321);
        auto incoming = b;
        incoming.session_id[0] ^= 1;
        incoming.target_code = localCode;
        transmit(KR_FRAME_SESSION_REQUEST, incoming, kr_msg_encode_session_request);
        kr_msg_session_accept accepted{};
        std::memcpy(accepted.session_id, b.session_id, 16);
        accepted.granted_permissions = 7;
        transmit(KR_FRAME_SESSION_ACCEPT, accepted, kr_msg_encode_session_accept);
        EstadoSesion state;
        wait_until([&] { return leer_sesion(second, state) && state.rol == Rol::Viendo; });
        CHECK(leer_sesiones().size() == 3 && leer_sesion(first, state) && state.rol == Rol::Pidiendo);
        std::memcpy(accepted.session_id, firstRequest.session_id, 16);
        transmit(KR_FRAME_SESSION_ACCEPT, accepted, kr_msg_encode_session_accept);
        wait_until([&] { return leer_sesion(first, state) && state.rol == Rol::Viendo; });
        constexpr wchar_t local[] = L"Texto local";
        put_fake_text(local, sizeof local);
        fake::routeClipboard(window, first);
        fake::syncClipboard(window);
        kr_msg_clipboard packet{};
        expect(KR_FRAME_CLIPBOARD, packet, kr_msg_decode_clipboard);
        CHECK(!std::memcmp(packet.session_id, firstRequest.session_id, 16));
        fake::routeClipboard(window, second);
        CHECK(fake::clip.sequence == fake::sequence && fake::sentTo == first);
        fake::pasteClipboard(window, second);
        expect(KR_FRAME_CLIPBOARD, packet, kr_msg_decode_clipboard);
        CHECK(!std::memcmp(packet.session_id, b.session_id, 16));
        std::memcpy(packet.session_id, firstRequest.session_id, 16);
        packet.text = reinterpret_cast<const uint8_t*>("Privado");
        packet.size = 7;
        transmit(KR_FRAME_CLIPBOARD, packet, kr_msg_encode_clipboard);
        const DWORD seq = fake::sequence;
        wait_until([&] {
            fake::receiveClipboard(window, first);
            CHECK(fake::clip.generation == second && fake::sequence == seq);
            fake::routeClipboard(window, first);
            if (fake::sequence != seq) return true;
            fake::routeClipboard(window, second);
            return false;
        });
        fake::routeClipboard(window, second);
        fake::pasteClipboard(window, second);
        CHECK(fake::sentSequence != fake::sequence && fake::clip.sequence == fake::sequence);
        fake::routeClipboard(window, 0);
        fake::fakeEmptyClipboard();
        terminar_sesion(first);
        kr_msg_close closed{};
        expect(KR_FRAME_CLOSE, closed, kr_msg_decode_close);
        CHECK(!std::memcmp(closed.session_id, firstRequest.session_id, 16) && !leer_sesion(first, state));
        kr_msg_input key{};
        key.kind = KR_INPUT_KEY_DOWN;
        key.key = 'A';
        CHECK(!send_input(key, first) && send_input(key, second));
        expect(KR_FRAME_INPUT, key, kr_msg_decode_input);
        CHECK(!std::memcmp(key.session_id, b.session_id, 16));
        terminar_sesiones();
        expect(KR_FRAME_CLOSE, closed, kr_msg_decode_close);
        kr_msg_session_reject denied{};
        expect(KR_FRAME_SESSION_REJECT, denied, kr_msg_decode_session_reject);
        CHECK(!std::memcmp(denied.session_id, incoming.session_id, 16));
        FinishedSession finished;
        CHECK(take_finished(finished) && finished.generation == first && finished.code == 123456789);
        CHECK(take_finished(finished) && finished.generation == second && finished.code == 987654321 &&
              !std::memcmp(finished.wire.data(), b.session_id, 16) && leer_sesiones().empty());
    }

    struct SessionCase { uint32_t platform, permissions; };
    const SessionCase cases[] = {{KR_PLATFORM_ANDROID, 1}, {KR_PLATFORM_ANDROID, 7},
                                 {KR_PLATFORM_UNSPECIFIED, 1}, {KR_PLATFORM_WINDOWS, 7}};
    for (const auto& session : cases) {
        const uint32_t permissions = session.permissions;
        CHECK(pedir_sesion(123456789, nullptr, 0));
        kr_msg_session_request request{};
        expect(KR_FRAME_SESSION_REQUEST, request, kr_msg_decode_session_request);
        CHECK(request.permissions == 15 && !request.access_proof_size && request.features == KR_FEATURES_KNOWN);
        kr_msg_session_accept reply{};
        std::memcpy(reply.session_id, request.session_id, 16);
        reply.granted_permissions = permissions;
        reply.platform = session.platform;
        // Entrada 041: el último caso simula un equipo asistido nuevo, que acepta el flujo.
        const bool flujo = session.platform == KR_PLATFORM_WINDOWS;
        if (flujo) reply.features = KR_FEATURES_KNOWN;
        transmit(KR_FRAME_SESSION_ACCEPT, reply, kr_msg_encode_session_accept);
        wait_until([] { return leer_sesion().rol == Rol::Viendo; });
        CHECK(leer_sesion().platform == reply.platform && leer_sesion().flujo == flujo);
        const uint32_t generation = leer_sesion().generation;
        kr_msg_settings query{};
        query.op = KR_SETTINGS_GET;
        CHECK(!send_settings(generation+1, query));
        CHECK(send_settings(generation, query) == flujo);
        if (flujo) {
            expect(KR_FRAME_SETTINGS, query, kr_msg_decode_settings);
            CHECK(!std::memcmp(query.session_id, reply.session_id, 16));
            query.op = KR_SETTINGS_CHECKED;
            strcpy_s(query.detail, "OK");
            CHECK(!send_settings(generation, query));
            transmit(KR_FRAME_SETTINGS, query, kr_msg_encode_settings);
            wait_until([&] { return take_settings(generation, query); });
            CHECK(query.op == KR_SETTINGS_CHECKED);
        }
        CHECK(!send_desktop(generation + 1, KR_SYSTEM_LOCK));
        CHECK(!send_desktop(generation, KR_PRIVACY_ON));
        CHECK(!send_desktop(generation, KR_MONITOR_SELECT, 2, 1));
        if (!flujo) {
            CHECK(!send_desktop(generation, KR_PRIVACY_ENABLE));
            CHECK(!send_desktop(generation, KR_SYSTEM_LOGOFF));
        } else {
            kr_msg_desktop list{};
            std::memcpy(list.session_id, reply.session_id, 16);
            list.count = 2;
            list.op = KR_MONITOR_LIST;
            list.selected = list.revision = 1;
            list.monitors[0] = {0, 0, 1280, 720};
            list.monitors[1] = {-1280, 0, 0, 720};
            transmit(KR_FRAME_MONITORS, list, [](const kr_msg_desktop* m, uint8_t* data, size_t size, size_t* n) {
                return kr_msg_encode_desktop(KR_FRAME_MONITORS, m, data, size, n);
            });
            wait_until([] { return leer_sesion().screens.count == 2; });
            CHECK(!send_desktop(generation, KR_MONITOR_SELECT, 3, 1));
            CHECK(send_desktop(generation, KR_MONITOR_SELECT, 2, 1));
            kr_msg_desktop choice{};
            expect(KR_FRAME_MONITORS, choice, [](const uint8_t* data, size_t size, kr_msg_desktop* m) {
                return kr_msg_decode_desktop(KR_FRAME_MONITORS, data, size, m);
            });
            CHECK(choice.op == KR_MONITOR_SELECT && choice.selected == 2 && choice.revision == 1);
        }
        {
            kr_msg_cursor puntero{};
            std::memcpy(puntero.session_id, reply.session_id, 16);
            puntero.shape = KR_CURSOR_HAND;
            puntero.x = 100;
            puntero.y = 200;
            puntero.visible = 1;
            transmit(KR_FRAME_CURSOR, puntero, kr_msg_encode_cursor);
            if (flujo) {
                kr_msg_cursor visto{};
                wait_until([&] { return remote_cursor(visto, generation); });
                CHECK(visto.shape == KR_CURSOR_HAND && visto.x == 100 && visto.y == 200 && visto.visible == 1);
                CHECK(!remote_cursor(visto, generation + 1));
                video_shown(41, generation - 1);  // de otra sesión: no se confirma
                video_shown(42, generation);
                kr_msg_video_ack acuse{};
                expect(KR_FRAME_VIDEO_ACK, acuse, kr_msg_decode_video_ack);
                CHECK(acuse.sequence == 42 && !std::memcmp(acuse.session_id, reply.session_id, 16));
            } else {
                Sleep(100);
                kr_msg_cursor visto{};
                CHECK(!remote_cursor(visto, generation));  // sin flujo negociado se ignora
                video_shown(7, generation);              // y no se envía ningún acuse
            }
        }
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
        }
        CHECK(!files_allowed(leer_sesion()) && !send_files({L"ignorado"}, generation));
        CHECK(!send_chat("tarde", generation - 1));
        CHECK(send_chat("hola", generation) == flujo);
        if (flujo) {
            kr_msg_chat msg{};
            expect(KR_FRAME_CHAT, msg, kr_msg_decode_chat);
            std::memcpy(msg.session_id, reply.session_id, 16);
            msg.text = reinterpret_cast<const uint8_t*>("Hola");
            msg.size = 4;
            transmit(KR_FRAME_CHAT, msg, kr_msg_encode_chat);
            std::wstring line;
            wait_until([&] { return take_chat(line, generation); });
            CHECK(line == L"Hola");
        }
        exchange_text(window, reply.session_id, permissions == 7);
        terminar_sesion(leer_sesion().generation);
        FinishedSession ended;
        CHECK(take_finished(ended) && !std::memcmp(ended.wire.data(), reply.session_id, 16) && !take_finished(ended));
        CHECK(leer_sesion().platform == KR_PLATFORM_UNSPECIFIED);
        kr_msg_close close{};
        expect(KR_FRAME_CLOSE, close, kr_msg_decode_close);
    }
    test_file_worker();
    if (!benchmark) test_clip_worker();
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
    CHECK(leer_sesion().permisos == 15);
    terminar_sesion(leer_sesion().generation);
    expect(KR_FRAME_SESSION_REJECT, reject, kr_msg_decode_session_reject);
    for (int i = 0; i < 6; ++i) {
        request.access_proof[0] = i == 5 ? testProof[0] : static_cast<uint8_t>(testProof[0] ^ 1);
        transmit(KR_FRAME_SESSION_REQUEST, request, kr_msg_encode_session_request);
        expect(KR_FRAME_SESSION_REJECT, reject, kr_msg_decode_session_reject);
        CHECK(reject.reason == KR_REJECT_WRONG_PASSWORD);
    }
    request.access_proof_size = 0;
    request.features = 0;  // las pruebas siguientes simulan un técnico 0.4.x (sin flujo)
    CHECK(!update_session_options({true, 0, 4000}));
    CHECK(!update_session_options({true, 30, 0}));
    CHECK(update_session_options({false, 15, 1800}));
    transmit(KR_FRAME_SESSION_REQUEST, request, kr_msg_encode_session_request);
    expect(KR_FRAME_SESSION_REJECT, reject, kr_msg_decode_session_reject);
    CHECK(reject.reason == KR_REJECT_BLOCKED);
    CHECK(update_session_options({true, 30, 4000}));
    if (!benchmark) for (uint32_t permissions : {1u, 7u}) {
        transmit(KR_FRAME_SESSION_REQUEST, request, kr_msg_encode_session_request);
        wait_until([] { return leer_sesion().rol == Rol::Preguntado; });
        const auto gen = leer_sesion().generation;
        responder_solicitud(permissions, gen);
        start_sharing(gen);
        kr_msg_session_accept grant{};
        expect(KR_FRAME_SESSION_ACCEPT, grant, kr_msg_decode_session_accept);
        CHECK(grant.granted_permissions == permissions);
        exchange_text(window, grant.session_id, permissions == 7);
        terminar_sesion(leer_sesion().generation);
        kr_msg_close close{};
        expect(KR_FRAME_CLOSE, close, kr_msg_decode_close);
    }
    if (!benchmark) test_desktop_sharing(request);
    if (!benchmark) test_manager_receiver(request);
    if (!benchmark) test_two_technicians(request);
    if (!benchmark) test_flow_sharing(request);
    if (!benchmark) test_flow_scaling(request);
    transmit(KR_FRAME_SESSION_REQUEST, request, kr_msg_encode_session_request);
    wait_until([] { return leer_sesion().rol == Rol::Preguntado; });
    responder_solicitud(1, leer_sesion().generation);
    CHECK(leer_sesion().rol == Rol::Preparando && leer_sesion().permisos == 1);
    if (!benchmark) {
        InterlockedExchange(&stillCapture, 1);
        start_sharing(leer_sesion().generation);
        kr_msg_session_accept grant{};
        expect(KR_FRAME_SESSION_ACCEPT, grant, kr_msg_decode_session_accept);
        auto keyframe = [] {
            uint8_t header[KR_FRAME_HEADER_SIZE];
            receive(header, sizeof header);
            kr_frame_header h{};
            CHECK(kr_frame_decode_header(header, sizeof header, &h) == KR_OK && h.type == KR_FRAME_VIDEO);
            std::vector<uint8_t> body(h.payload_length);
            receive(body.data(), body.size());
            kr_msg_video video{};
            CHECK(kr_msg_decode_video(body.data(), body.size(), &video) == KR_OK && video.keyframe && video.width == 64);
        };
        keyframe();
        // Entrada 045: con la imagen quieta llegan unos pocos cuadros de refinamiento y después nada más.
        unsigned refinados = 0;
        uint8_t tipo = 0;
        std::vector<uint8_t> cuerpo;
        while (read_frame(400, tipo, cuerpo)) {
            CHECK(tipo == KR_FRAME_VIDEO);
            kr_msg_video v{};
            CHECK(kr_msg_decode_video(cuerpo.data(), cuerpo.size(), &v) == KR_OK && !v.keyframe && v.width == 64);
            ++refinados;
        }
        std::printf("pantalla quieta: %u cuadros de refinamiento\n", refinados);
        CHECK(refinados >= 1 && refinados <= 3);  // entrada 048: tres pasos
        u_long queued = 0;
        CHECK(ioctlsocket(peer, FIONREAD, &queued) == 0 && queued == 0);
        CHECK(update_session_options({true, 15, 1800}));
        keyframe();  // el cambio real de preferencias reinicia el codificador
    }
    if (benchmark) {
        start_sharing(leer_sesion().generation);
        kr_msg_session_accept grant{};
        expect(KR_FRAME_SESSION_ACCEPT, grant, kr_msg_decode_session_accept);
        LARGE_INTEGER freq, first{}, now{};
        QueryPerformanceFrequency(&freq);
        for (int i = 0; i <= 90; ++i) {
            uint8_t header[KR_FRAME_HEADER_SIZE];
            receive(header, sizeof header);
            kr_frame_header h{};
            CHECK(kr_frame_decode_header(header, sizeof header, &h) == KR_OK && h.type == KR_FRAME_VIDEO);
            std::vector<uint8_t> body(h.payload_length);
            receive(body.data(), body.size());
            kr_msg_video video{};
            CHECK(kr_msg_decode_video(body.data(), body.size(), &video) == KR_OK && video.width == 1280);
            QueryPerformanceCounter(&now);
            if (!i) first = now;
        }
        std::printf("VP8 1280x720 TCP local: 90 intervalos, %.2f FPS\n",
                    90.0 * freq.QuadPart / (now.QuadPart - first.QuadPart));
    }
    closesocket(peer);
    wait_until([] { return leer_sesion().rol == Rol::Ninguno; });
    detener_sesiones(2000);
    DestroyWindow(window);
}
}  // namespace

int main(int argc, char** argv) {
    benchmark = argc == 2 && !std::strcmp(argv[1], "--fps");
    WSADATA wsa{};
    CHECK(WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
    CHECK(kr_access_proof(testPassword, sizeof testPassword - 1, localCode, testProof) == KR_OK);
    CHECK(installation::command(L"", nullptr).empty());
    CHECK(installation::command(L"bad\"path", nullptr).empty());
    CHECK(installation::command(L"C:\\Kairos Remote\\app.exe", L"/segundo-plano") ==
          L"\"C:\\Kairos Remote\\app.exe\" /segundo-plano");
    test_events();
    test_escala();
    test_control_tasa();
    test_reescalar();
    test_attempts();
    test_sessions();
    WSACleanup();
    std::printf("OK: entrada, bloqueo y sesiones en loopback con identidad de prueba\n");
}
