// Sesiones remotas con el relay (relay/servidor.py, protocolo en motor/PROTOCOLO.md).
//
// Hilo de red: espera el alta en el panel, se conecta al relay (TLS 1.3 del motor sobre un
// socket no bloqueante), se presenta con HELLO y mantiene la conexión con PING. Lee y escribe
// tramas sin bloquearse: la interfaz y el hilo de captura solo encolan lo que hay que enviar.
//
// La captura y el control empiezan después de mostrar el indicador local.
#include "sesion.h"

#include "identidad.h"
#include "control.h"
#include "tramas.h"
#include "clipfiles.h"
#include "trabajador.h"
#include "escala.h"
#include "flujo.h"

#include <process.h>

#include <cstdio>
#include <deque>
#include <list>
#include <memory>

#ifdef KAIROS_TEST_CAPTURE
// El relay simulado nunca captura el escritorio de quien ejecuta las pruebas.
clipfiles::Paths test_read_files();
bool test_put_files(const clipfiles::Paths& paths);
bool test_inject(const kr_msg_input& m);
bool test_privacy_available();
kr_status test_open(kr_capturer**);
kr_status test_frame(kr_capturer*, kr_image*);
void test_close(kr_capturer*);
#define kr_capturer_open test_open
#define kr_capturer_frame test_frame
#define kr_capturer_close test_close
#define kr_capturer_draw_cursor(c, d) KR_OK
#define kr_capturer_cursor test_cursor
kr_status test_cursor(kr_capturer*, kr_cursor_state*);
#endif

namespace {

constexpr DWORD kEsperaWelcomeMs = 15000;
constexpr int kMaxVideosEnCola = 1;
constexpr DWORD kClaveCadaMs = 3000;  // fotograma clave periódico: el relay puede descartar video
// Con flujo (entradas 041, 044 y 048): se envía mientras haya menos de kVentanaMax cuadros en vuelo y el
// más viejo sin acuse no supere el plazo de la ruta (su retardo mínimo más un margen, flujo.h). La tasa la
// ajusta flujo::ControlTasa con lo que la red entrega de verdad.
constexpr uint64_t kVentanaMin = 2, kVentanaMax = 8;
constexpr DWORD kSinAcuseMs = 1500;       // sin acuse durante este tiempo se envía igual uno más
constexpr DWORD kRecuperarMs = 4000;      // sin ningún acuse tanto tiempo: el relay pudo descartar, va un clave
constexpr uint32_t kKbpsMinimo = 1000;    // entrada 045: con menos el texto se vuelve ilegible
// Entrada 048: refinamiento de una pantalla quieta en tres pasos. El primero con la tasa normal; los otros
// con el cuantizador acotado, así el texto queda nítido aunque la red sea lenta. Un cambio chico (el cursor
// de texto que titila, un reloj) no reinicia el refinamiento: antes la imagen nunca llegaba a refinarse.
constexpr unsigned kRefinamientos = 3;
constexpr DWORD kRefinarMs[kRefinamientos] = {120, 350, 800};  // quieto desde hace
constexpr uint32_t kRefinarCalidad[kRefinamientos] = {0, 24, 12};  // cuantizador máximo (0 = normal)
constexpr uint32_t kCambioChicoFilas = 40;  // filas cambiadas que todavía cuentan como cambio chico
// Pantallas muy grandes (4K): se codifica a lo sumo ~4,2 Mpx para que cada cuadro no tarde demasiado.
constexpr uint64_t kAreaMaxima = 4200000;

struct Salida {
    std::vector<uint8_t> datos;
    bool video = false;
    uint32_t generation = 0;
};

struct Session {
    Session() { InitializeCriticalSection(&cs_foto); }
    ~Session() {
        kr_decoder_close(dec);
        DeleteCriticalSection(&cs_foto);
        if (captura) CloseHandle(captura);
        if (fileThread) CloseHandle(fileThread);
        if (fileEvent) CloseHandle(fileEvent);
    }
    kr_decoder* dec = nullptr;
    ViewerFrame decoded;
    EstadoSesion vista;
    uint8_t sesion[KR_SESSION_ID_SIZE] = {};
    int videos = 0;
    Pressed injected;
    kr_rect desktop{}, area{};
    uint32_t captureRevision = 0;
    bool privacyRequested = false;
    DWORD privacyLast = 0;
    std::deque<std::wstring> chat;
    std::deque<kr_msg_settings> settings;
    HANDLE fileThread = nullptr, fileEvent = nullptr;
    std::deque<std::vector<uint8_t>> incoming;
    std::vector<std::wstring> paths;
    clipfiles::Paths paste;
    kr_msg_input pasteClick{};
    DWORD fileSequence = 0;
    bool cancelPaste = false;
    std::deque<transfer::Request> commands;
    std::deque<transfer::Reply> replies;
    transfer::Progress progress[2], managerProgress;
    uint32_t cancel[2]{};
    bool progressPending = false;
    DWORD lastProgress[2]{};
    std::string clipboard;
    bool clipboardPending = false, writingClipboard = false;
    std::deque<kr_msg_input> deferredInput;
    char password[128]{};
    size_t passwordSize = 0;
    bool requestPending = false;
    // Entrada 041.
    uint32_t flujoPedido = 0;    // equipo asistido: funciones que pidió el técnico
    uint64_t acuse = 0;          // equipo asistido: último VIDEO confirmado (válido con hayAcuse)
    bool hayAcuse = false;
    DWORD acuseTick = 0;
    DWORD acuseLlegada = 0;      // entrada 048: cuándo llegó el último acuse (para medir el retardo)
    kr_msg_cursor cursor{};      // técnico: último puntero del otro equipo
    bool hayCursor = false;
    bool cursorPending = false;

    CRITICAL_SECTION cs_foto;
    ViewerFrame latest;
    volatile LONG foto_avisada = 0;

    HANDLE captura = nullptr;
    volatile LONG capturando = 0;
};

// Una sola conexión. La lista y los estados se protegen con cs. Solo el hilo de
// red retira objetos, después de que ambos trabajadores hayan salido.
struct Compartido {
    CRITICAL_SECTION cs;
    std::list<std::unique_ptr<Session>> sessions;
    EstadoSesion vista;
    std::deque<EstadoSesion> ended;
    std::deque<FinishedSession> finished;
    std::deque<Salida> cola;
    std::deque<kr_msg_prechat> chats;
    AccessAttempts attempts;
    HANDLE privacyStop = nullptr, privacyThread = nullptr;
    bool privacyRunning = false;
    ConfigSesiones config;
    HWND ventana = nullptr;
    UINT mensaje = 0;
    HANDLE parar = nullptr;
    HANDLE hay_salida = nullptr;
    HANDLE hilo = nullptr;
    Cancelador cancelador;
};

Compartido* g = nullptr;

// 055: independiente de g (la interfaz lo fija antes de iniciar las sesiones y al aplicar Ajustes).
SRWLOCK chatNameLock = SRWLOCK_INIT;
char chatNameValue[129]{};

struct Bloqueo {
    explicit Bloqueo(CRITICAL_SECTION* c) : cs(c) { EnterCriticalSection(cs); }
    ~Bloqueo() { LeaveCriticalSection(cs); }
    CRITICAL_SECTION* cs;
};

unsigned __stdcall file_worker(void*);

Session* lookup(uint32_t id) {
    for (auto& item : g->sessions)
        if (item->vista.generation == id && item->vista.rol != Rol::Ninguno) return item.get();
    return nullptr;
}

Session* by_wire(const uint8_t* id) {
    for (auto& item : g->sessions)
        if (item->vista.rol != Rol::Ninguno && !std::memcmp(item->sesion, id, KR_SESSION_ID_SIZE)) return item.get();
    return nullptr;
}

Session* create_session(const uint8_t* id) {
    static uint32_t serial = 0;
    unsigned count = 0;
    for (auto& item : g->sessions) if (item->vista.rol != Rol::Ninguno) ++count;
    if (count >= 16 || by_wire(id)) return nullptr;
    auto item = std::make_unique<Session>();
    auto* ctx = item.get();
    do { ++serial; } while (!serial || lookup(serial));
    ctx->vista.generation = serial;
    ctx->vista.relay = EstadoRelay::Conectado;
    std::memcpy(ctx->sesion, id, KR_SESSION_ID_SIZE);
    ctx->fileEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!ctx->fileEvent) return nullptr;
    ctx->fileThread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, file_worker, ctx, 0, nullptr));
    if (!ctx->fileThread) return nullptr;
    g->sessions.push_back(std::move(item));
    return ctx;
}

void avisar() { PostMessageW(g->ventana, g->mensaje, 0, 0); }

std::wstring ancho(const char* s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    if (n <= 1) return std::wstring();
    std::wstring w(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
    return w;
}

// ---- Cola de salida (con g->cs tomado) --------------------------------------------------

void encolar(Session* ctx, std::vector<uint8_t> datos, bool video = false) {
    if (datos.empty()) return;
    // Conservar el orden de INPUT y de los mensajes de sesión. Una trama a medio
    // escribir nunca se interrumpe (el transporte es un flujo).
    auto pos = g->cola.end();
    if (datos[3] == KR_FRAME_INPUT || datos[3] == KR_FRAME_VIDEO_ACK || video || datos[3] == KR_FRAME_CURSOR) {
        // VIDEO, acuses y control pasan delante del bloque que aún no empezó a escribirse.
        while (pos != g->cola.begin() && (pos - 1)->datos[3] == KR_FRAME_FILE) --pos;
    }
    if (datos[3] == KR_FRAME_INPUT) {
        // Un pegado debe seguir al texto que acaba de copiarse.
        while (pos != g->cola.begin() && (pos - 1)->video) --pos;
    }
    g->cola.insert(pos, Salida{std::move(datos), video, ctx ? ctx->vista.generation : 0});
    if (video) ++ctx->videos;
    SetEvent(g->hay_salida);
}

template <typename M, typename F>
std::vector<uint8_t> mensaje(uint8_t tipo, const M& m, F codificar) {
    uint8_t buf[256];
    size_t n = 0;
    if (codificar(&m, buf, sizeof buf, &n) != KR_OK) return {};
    auto frame = armar_trama(tipo, buf, n);
    if (tipo == KR_FRAME_SESSION_REQUEST || tipo == KR_FRAME_HELLO) SecureZeroMemory(buf, sizeof buf);
    return frame;
}

std::vector<uint8_t> cierre(const uint8_t* sesion, uint32_t motivo) {
    kr_msg_close m{};
    std::memcpy(m.session_id, sesion, KR_SESSION_ID_SIZE);
    m.reason = motivo;
    return mensaje(KR_FRAME_CLOSE, m, kr_msg_encode_close);
}

std::vector<uint8_t> rechazo(const uint8_t* sesion, uint32_t motivo) {
    kr_msg_session_reject m{};
    std::memcpy(m.session_id, sesion, KR_SESSION_ID_SIZE);
    m.reason = motivo;
    return mensaje(KR_FRAME_SESSION_REJECT, m, kr_msg_encode_session_reject);
}

void poner_aviso(Session* ctx, const std::wstring& texto) {
    ctx->vista.aviso = texto;
    ++ctx->vista.avisos;
    if (ctx->vista.rol == Rol::Ninguno && !g->ended.empty()) {
        g->ended.back() = ctx->vista;
        g->vista = ctx->vista;
    }
}

const wchar_t* texto_rechazo(uint32_t motivo) {
    switch (motivo) {
        case KR_REJECT_DECLINED: return L"El equipo rechazó la solicitud.";
        case KR_REJECT_TIMEOUT: return L"El equipo no respondió a tiempo.";
        case KR_REJECT_BUSY: return L"El equipo está en otra sesión. Probá más tarde.";
        case KR_REJECT_BLOCKED: return L"El equipo no acepta solicitudes en este momento.";
        case KR_REJECT_WRONG_PASSWORD: return L"Contraseña incorrecta o bloqueada por intentos fallidos.";
        case KR_REJECT_OFFLINE: return L"El equipo no está conectado o el ID no existe.";
        default: return L"No se pudo iniciar la sesión.";
    }
}

bool inject(Session* ctx, const kr_msg_input& m) {
#ifdef KAIROS_TEST_CAPTURE
    (void)ctx;
    return test_inject(m);
#else
    INPUT events[128];
    const UINT count = build_inputs(m, events, ctx->area, ctx->desktop);
    return count && SendInput(count, events, sizeof(INPUT)) == count;
#endif
}

#include "desktop.inc"

// Todos los caminos de cierre pasan por aquí con g->cs tomado, incluso los cortes de red.
void reset_session(Session* ctx) {
    // Evitar acciones, imágenes y texto atrasados después de Finalizar o de un corte.
    for (auto it = g->cola.begin(); it != g->cola.end();) {
        if (it->generation != ctx->vista.generation) { ++it; continue; }
        const uint8_t type = it->datos[3];
        if (it->video || type == KR_FRAME_INPUT || type == KR_FRAME_CLIPBOARD || type == KR_FRAME_VIDEO_ACK ||
            type == KR_FRAME_CURSOR || type == KR_FRAME_CHAT || type == KR_FRAME_FILE ||
            type == KR_FRAME_MONITORS || type == KR_FRAME_PRIVACY || type == KR_FRAME_SYSTEM || type == KR_FRAME_SETTINGS) {
            if (it->video) --ctx->videos;
            it = g->cola.erase(it);
        } else ++it;
    }
    if (ctx->vista.rol == Rol::Viendo) {
        SessionId id{};
        std::memcpy(id.data(), ctx->sesion, id.size());
        g->finished.push_back({id, ctx->vista.generation, ctx->vista.otro, ctx->vista.quien});
    }
    ctx->chat.clear();
    ctx->settings.clear();
    ctx->incoming.clear();
    ctx->paths.clear();
    ctx->commands.clear();
    ctx->vista.clipFiles = {};
    ctx->paste.clear();
    ctx->replies.clear();
    ctx->managerProgress = {};
    ctx->cancel[0] = ctx->cancel[1] = 0;
    ctx->progress[0] = ctx->progress[1] = {};
    ctx->progressPending = false;
    ctx->privacyRequested = false;
    ctx->vista.screens = {};
    ctx->vista.privacy = KR_PRIVACY_OFF;
    ctx->vista.features = 0;
    SetEvent(ctx->fileEvent);
    ctx->vista.rol = Rol::Ninguno;
    ctx->vista.permisos = 0;
    ctx->vista.platform = KR_PLATFORM_UNSPECIFIED;
    ctx->vista.flujo = false;
    ctx->flujoPedido = 0;
    ctx->hayAcuse = false;
    ctx->hayCursor = false;
    ctx->injected.release([ctx](const kr_msg_input& key) { inject(ctx, key); });
    ctx->clipboard.clear();
    ctx->clipboardPending = ctx->writingClipboard = false;
    ctx->deferredInput.clear();
    SecureZeroMemory(ctx->password, sizeof ctx->password);
    ctx->passwordSize = 0;
    ctx->requestPending = false;
    InterlockedExchange(&ctx->capturando, 0);
    g->vista = ctx->vista;
    g->ended.push_back(ctx->vista);
}

// El hilo del relay deriva la prueba sin retener el bloqueo ni detener la interfaz.
void prepare_request(Session* ctx) {
    kr_msg_session_request m{};
    char password[128];
    size_t size;
    uint32_t generation;
    {
        Bloqueo lock(&g->cs);
        if (!ctx->requestPending) return;
        generation = ctx->vista.generation;
        m.target_code = ctx->vista.otro;
        m.permissions = kSessionPermissions;
        m.features = KR_FEATURES_KNOWN;
        std::memcpy(m.session_id, ctx->sesion, sizeof m.session_id);
        AcquireSRWLockShared(&chatNameLock);
        std::memcpy(m.chat_name, chatNameValue, sizeof m.chat_name);
        ReleaseSRWLockShared(&chatNameLock);
        size = ctx->passwordSize;
        std::memcpy(password, ctx->password, size);
        SecureZeroMemory(ctx->password, sizeof ctx->password);
        ctx->passwordSize = 0;
    }
    const bool ok = !size || kr_access_proof(password, size, m.target_code, m.access_proof) == KR_OK;
    SecureZeroMemory(password, sizeof password);
    m.access_proof_size = size ? 32u : 0u;
    Bloqueo lock(&g->cs);
    if (ctx->requestPending && generation == ctx->vista.generation) {
        auto frame = ok ? mensaje(KR_FRAME_SESSION_REQUEST, m, kr_msg_encode_session_request) : std::vector<uint8_t>();
        ctx->requestPending = false;
        if (frame.empty()) {
            reset_session(ctx);
            poner_aviso(ctx, L"No se pudo preparar la solicitud.");
            avisar();
        } else encolar(ctx, std::move(frame));
    }
    SecureZeroMemory(&m, sizeof m);
}

// ---- Captura (equipo asistido) ------------------------------------------------------------

void fin_por_error_local(Session* ctx, const wchar_t* texto) {
    Bloqueo b(&g->cs);
    if (ctx->vista.rol != Rol::Compartiendo) return;
    encolar(ctx, cierre(ctx->sesion, KR_CLOSE_ERROR));
    reset_session(ctx);
    poner_aviso(ctx, texto);
    avisar();
}

unsigned __stdcall hilo_captura(void* data) {
    auto* ctx = static_cast<Session*>(data);
    uint8_t sesion[KR_SESSION_ID_SIZE];
    bool flujo;
    {
        Bloqueo b(&g->cs);
        std::memcpy(sesion, ctx->sesion, sizeof sesion);
        flujo = ctx->vista.flujo;
    }
    kr_capturer* cap = nullptr;
    uint32_t revision = 0;
    bool initialized = false;
    kr_msg_cursor cursorEnviado{};
    bool hayCursorEnviado = false;
    DWORD cursorTick = 0;
    kr_encoder* enc = nullptr;
    uint32_t w = 0, h = 0;
    uint64_t secuencia = 0;
    DWORD ultima_clave = 0, ultimo_envio = GetTickCount();
    DWORD ultimo_cambio = 0, ultimo_cualquiera = 0;
    // Entrada 048: siempre la resolución completa (bajarla al 50 % con poca red dejaba el texto ilegible
    // para siempre); solo las pantallas muy grandes se achican. w y h son los de la captura.
    unsigned nivel = 0;
    uint32_t ew = 0, eh = 0;  // tamaño que se codifica
    std::vector<uint8_t> reducida, temp;
    unsigned refinamientos = 0;
    uint32_t calidad = 0;     // cuantizador máximo vigente en el codificador (0 = normal)
    constexpr size_t kEnvios = 64;  // momento de envío de los últimos VIDEO, por secuencia
    DWORD envios[kEnvios] = {};
    bool forzar = true;
    uint32_t fps = 0, kbps = 0, kbpsActual = 0;
    flujo::ControlTasa control;
    uint64_t acuseVisto = 0;
    bool hayAcuseVisto = false;
    DWORD bloqueadoMs = 0;
    DWORD evaluacion = GetTickCount();
    std::vector<uint8_t> previous;
    LARGE_INTEGER frequency, tick;
    QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&tick);
    LONGLONG deadline = tick.QuadPart;
    // El modo de alta resolución solo se reconoce en versiones recientes.
    // No se agrega ninguna importación nueva en Vista.
    using CreateTimer = HANDLE(WINAPI*)(LPSECURITY_ATTRIBUTES, LPCWSTR, DWORD, DWORD);
    const FARPROC address = GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "CreateWaitableTimerExW");
    CreateTimer createTimer = nullptr;
    std::memcpy(&createTimer, &address, sizeof createTimer);
    constexpr DWORD highResolution = 2;
    HANDLE timer = createTimer ? createTimer(nullptr, nullptr, highResolution, TIMER_ALL_ACCESS) : nullptr;
    if (!timer) timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
    while (InterlockedCompareExchange(&ctx->capturando, 1, 1) == 1 && WaitForSingleObject(g->parar, 0) == WAIT_TIMEOUT) {
        const DWORD t0 = GetTickCount();
        uint32_t requested;
        kr_rect area;
        bool room, frenado = false, recuperar = false;
        SessionOptions options;
        {
            Bloqueo lock(&g->cs);
            requested = ctx->captureRevision;
            area = ctx->area;
            room = ctx->videos < kMaxVideosEnCola;
            if (flujo && ctx->hayAcuse && (!hayAcuseVisto || ctx->acuse > acuseVisto)) {
                control.acuse(ctx->acuse, ctx->acuseLlegada);
                acuseVisto = ctx->acuse;
                hayAcuseVisto = true;
            }
            if (flujo && room && secuencia > 0) {
                // secuencia es la del próximo VIDEO; los enviados sin acuse son los posteriores al confirmado.
                const uint64_t sinAcuse = ctx->hayAcuse ? secuencia - 1 - ctx->acuse : secuencia;
                const uint64_t masViejo = ctx->hayAcuse ? ctx->acuse + 1 : 0;
                const DWORD edad = sinAcuse ? t0 - envios[masViejo % kEnvios] : 0;
                if (sinAcuse >= kVentanaMax || (sinAcuse >= kVentanaMin && edad >= control.plazoMs())) {
                    const DWORD desde = ctx->hayAcuse ? ctx->acuseTick : ultimo_envio;
                    room = t0 - desde >= kSinAcuseMs;
                    frenado = !room;
                    if (room) ctx->acuseTick = t0;  // un solo cuadro extra por plazo
                    // Nada confirmado en mucho tiempo: el relay pudo descartar cuadros; el próximo va completo.
                    recuperar = room && t0 - (ctx->hayAcuse ? ctx->acuseLlegada : ultimo_envio) >= kRecuperarMs;
                }
            }
            options = g->config.options;
        }
        if (!initialized || requested != revision) {
            kr_capturer_close(cap);
            cap = nullptr;
            kr_encoder_close(enc);
            enc = nullptr;
            previous.clear();
#ifdef KAIROS_TEST_CAPTURE
            (void)area;
            const kr_status opened = kr_capturer_open(&cap);
#else
            const kr_status opened = kr_capturer_open_rect(&area, &cap);
#endif
            if (opened != KR_OK) {
                fin_por_error_local(ctx, L"No se pudo capturar la pantalla de este equipo.");
                break;
            }
            initialized = true;
            revision = requested;
            if (flujo) kr_capturer_draw_cursor(cap, 0);
            hayCursorEnviado = false;
            w = h = 0;
            forzar = true;
        }
        if (recuperar) forzar = true;
        if (flujo && (cursorTick == 0 || t0 - cursorTick >= 15)) {
            kr_cursor_state cs{};
            if (kr_capturer_cursor(cap, &cs) == KR_OK && w > 1 && h > 1) {
                kr_msg_cursor m{};
                std::memcpy(m.session_id, sesion, sizeof sesion);
                m.shape = cs.shape;
                m.visible = cs.visible ? 1 : 0;
                if (cs.visible) {
                    m.x = static_cast<uint32_t>(MulDiv(cs.x, 65535, static_cast<int>(w) - 1));
                    m.y = static_cast<uint32_t>(MulDiv(cs.y, 65535, static_cast<int>(h) - 1));
                }
                if (!hayCursorEnviado || m.shape != cursorEnviado.shape || m.visible != cursorEnviado.visible ||
                    m.x != cursorEnviado.x || m.y != cursorEnviado.y) {
                    auto t = mensaje(KR_FRAME_CURSOR, m, kr_msg_encode_cursor);
                    Bloqueo b(&g->cs);
                    if (ctx->vista.rol == Rol::Compartiendo && revision == ctx->captureRevision && !t.empty()) {
                        encolar(ctx, std::move(t));
                        cursorEnviado = m;
                        hayCursorEnviado = true;
                    }
                }
            }
            cursorTick = t0 ? t0 : 1;
        }
        // Entrada 047, FPS automáticos: 60 mientras alguien usa el mouse o el teclado (también lo que llega del
        // técnico, que Windows cuenta como entrada) y 15 en reposo. El codificador queda abierto a 60.
        uint32_t ritmo = options.fps;
        if (options.autoFps) {
            LASTINPUTINFO ultima{sizeof ultima};
            ritmo = GetLastInputInfo(&ultima) && GetTickCount() - ultima.dwTime > 3000 ? 15 : 60;
        }
        if (fps != options.fps || kbps != options.kbps) {
            kr_encoder_close(enc);
            enc = nullptr;
            fps = options.fps;
            kbps = options.kbps;
            kbpsActual = kbps;
            control.iniciar(kbps, kKbpsMinimo, t0);
            bloqueadoMs = 0;
            evaluacion = t0;
        }
        // Entrada 048: la tasa sigue a lo que la red entrega (flujo.h), sin reiniciar el codificador.
        if (frenado) bloqueadoMs += 1000 / (ritmo ? ritmo : fps);
        if (flujo && t0 - evaluacion >= 1000) {
            const uint32_t nueva = control.evaluar(t0, bloqueadoMs);
            if (nueva != kbpsActual && (enc == nullptr || kr_encoder_set_bitrate(enc, nueva) == KR_OK)) kbpsActual = nueva;
            bloqueadoMs = 0;
            evaluacion = t0;
        }
        kr_image img;
        if (room && kr_capturer_frame(cap, &img) == KR_OK) {
            nivel = 0;
            while (nivel + 1 < escala::kNiveles &&
                   static_cast<uint64_t>(img.width) * img.height * escala::kNumerador[nivel] * escala::kNumerador[nivel] / 16 >
                       kAreaMaxima)
                ++nivel;
            uint32_t ow = img.width, oh = img.height;
            if (nivel) escala::medida(img.width, img.height, nivel, ow, oh);
            // Varias pantallas 4K pueden superar el límite incluso al 50 %.
            while (static_cast<uint64_t>(ow) * oh > kAreaMaxima || ow > 8192 || oh > 8192) {
                ow = (ow / 2) & ~1u;
                oh = (oh / 2) & ~1u;
            }
            if (enc == nullptr || img.width != w || img.height != h || ow != ew || oh != eh) {
                kr_encoder_close(enc);
                enc = nullptr;
                w = img.width;
                h = img.height;
                ew = ow;
                eh = oh;
                if (kr_encoder_open(ew, eh, fps, kbpsActual, &enc) != KR_OK) {
                    fin_por_error_local(ctx, L"No se pudo preparar el video de la pantalla.");
                    break;
                }
                forzar = true;
                calidad = 0;
            }
            // Ambas capturas entregan BGRA contiguo, incluido el cursor.
            const size_t bytes = static_cast<size_t>(img.stride) * h;
            // Entrada 045: cuando la imagen se queda quieta se envían unos cuadros más de la misma imagen: el
            // codificador aprovecha cada uno para mejorarla y el texto termina nítido. Antes quedaba para
            // siempre con la calidad del primer cuadro, que con movimiento es baja.
            bool cambio = forzar || previous.size() != bytes;
            uint32_t filas = cambio ? h : 0;
            if (!cambio) {
                // Contar filas distintas (hasta pasar el umbral de cambio chico): el resto ya es igual.
                const size_t fila = static_cast<size_t>(img.stride);
                for (uint32_t y = 0; y < h && filas <= kCambioChicoFilas; ++y)
                    if (std::memcmp(previous.data() + y * fila, img.pixels + y * fila, fila)) ++filas;
                if (filas > kCambioChicoFilas) filas = h;
                cambio = filas != 0;
            }
            if (cambio) ultimo_cualquiera = t0;
            if (cambio && filas > kCambioChicoFilas) {
                refinamientos = 0;
                ultimo_cambio = t0;
            } else if (cambio && refinamientos > 1) {
                refinamientos = 1;  // lo recién escrito también se refina con el cuantizador acotado
            }
            const bool refinar = !cambio && refinamientos < kRefinamientos &&
                                 t0 - ultimo_cambio >= kRefinarMs[refinamientos] && t0 - ultimo_cualquiera >= 100;
            // El cuantizador acotado vale solo para el cuadro de refinamiento; los cambios van con el normal.
            const uint32_t quiere = refinar ? kRefinarCalidad[refinamientos] : 0;
            if (refinar) ++refinamientos;
            if ((cambio || refinar) && enc != nullptr && quiere != calidad && kr_encoder_set_quality(enc, quiere) == KR_OK)
                calidad = quiere;
            kr_image fuente = img;
            if ((cambio || refinar) && (ew != w || eh != h)) {
                // Para reducciones grandes, cada pasada usa como máximo cuatro muestras por eje.
                while (fuente.width > 3 * ew || fuente.height > 3 * eh) {
                    const uint32_t halfW = fuente.width / 2, halfH = fuente.height / 2;
                    if (!escala::achicar(fuente.pixels, fuente.width, fuente.height, fuente.stride, halfW, halfH, temp))
                        break;
                    reducida.swap(temp);
                    fuente = {reducida.data(), halfW, halfH, halfW * 4};
                }
                auto& output = fuente.pixels == reducida.data() ? temp : reducida;
                if (!escala::achicar(fuente.pixels, fuente.width, fuente.height, fuente.stride, ew, eh, output)) {
                    fin_por_error_local(ctx, L"No se pudo reducir el escritorio virtual.");
                    break;
                }
                fuente = {output.data(), ew, eh, ew * 4};
            }
            if (cambio || refinar) {
                kr_packet pk;
                // Con flujo el relay no descarta: sin fotogramas clave periódicos (borraban la nitidez).
                const bool clave = forzar || (!flujo && t0 - ultima_clave >= kClaveCadaMs);
                if (kr_encoder_encode(enc, &fuente, clave ? 1 : 0, &pk) == KR_OK && pk.size > 0) {
                    forzar = true;  // si falla el empaquetado, resincronizar

                    if (pk.keyframe) ultima_clave = t0;
                    kr_msg_video m{};
                    std::memcpy(m.session_id, sesion, sizeof sesion);
                    envios[secuencia % kEnvios] = t0;
                    control.enviado(secuencia, t0, static_cast<uint32_t>(pk.size));
                    m.sequence = secuencia++;
                    m.width = ew;
                    m.height = eh;
                    m.keyframe = pk.keyframe;
                    m.data = pk.data;
                    m.size = pk.size;
                    std::vector<uint8_t> t(KR_FRAME_HEADER_SIZE + pk.size + 64);
                    size_t n = 0;
                    if (kr_msg_encode_video(&m, t.data() + KR_FRAME_HEADER_SIZE, t.size() - KR_FRAME_HEADER_SIZE, &n) ==
                        KR_OK) {
                        const kr_frame_header hd = {KR_FRAME_VIDEO, static_cast<uint32_t>(n)};
                        kr_frame_encode_header(&hd, t.data(), t.size());
                        t.resize(KR_FRAME_HEADER_SIZE + n);
                        previous.assign(img.pixels, img.pixels + bytes);
                        forzar = false;
                        Bloqueo b(&g->cs);
                        if (ctx->vista.rol == Rol::Compartiendo && revision == ctx->captureRevision)
                            encolar(ctx, std::move(t), true);
                        else --secuencia;
                        ultimo_envio = t0;
                    }
                }
            }
        }
        // Plazos absolutos para que la granularidad del reloj no se sume en cada cuadro.
        deadline += frequency.QuadPart / (ritmo ? ritmo : fps);
        QueryPerformanceCounter(&tick);
        const LONGLONG remaining = deadline - tick.QuadPart;
        if (remaining <= 0) { deadline = tick.QuadPart; continue; }
        LARGE_INTEGER due;
        due.QuadPart = -(remaining * 10000000 / frequency.QuadPart + 1);
        HANDLE waits[] = {g->parar, timer};
        if (timer && SetWaitableTimer(timer, &due, 0, nullptr, nullptr, FALSE))
            WaitForMultipleObjects(2, waits, FALSE, INFINITE);
        else WaitForSingleObject(g->parar, static_cast<DWORD>(remaining * 1000 / frequency.QuadPart));
    }
    if (timer) CloseHandle(timer);
    kr_encoder_close(enc);
    kr_capturer_close(cap);
    return 0;
}

void iniciar_captura(Session* ctx) {
    ctx->captura = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, hilo_captura, ctx, 0, nullptr));
    if (ctx->captura == nullptr) fin_por_error_local(ctx, L"No se pudo iniciar la captura de pantalla.");
}

// ---- Transporte no bloqueante -------------------------------------------------------------

int nb_send(void* user, const uint8_t* data, size_t len) {
    const SOCKET s = *static_cast<SOCKET*>(user);
    const int n = send(s, reinterpret_cast<const char*>(data), len > 65536 ? 65536 : static_cast<int>(len), 0);
    if (n > 0) return n;
    return n < 0 && WSAGetLastError() == WSAEWOULDBLOCK ? KR_IO_WOULD_BLOCK : -1;
}

int nb_recv(void* user, uint8_t* data, size_t len) {
    const SOCKET s = *static_cast<SOCKET*>(user);
    const int n = recv(s, reinterpret_cast<char*>(data), len > 65536 ? 65536 : static_cast<int>(len), 0);
    if (n > 0) return n;
    return n < 0 && WSAGetLastError() == WSAEWOULDBLOCK ? KR_IO_WOULD_BLOCK : -1;
}

struct Canal {
    SOCKET s = INVALID_SOCKET;
    kr_tls* tls = nullptr;

    // > 0 bytes, 0 = reintentar más tarde, < 0 = conexión terminada.
    int leer(uint8_t* buf, size_t n) {
        if (tls != nullptr) {
            size_t r = 0;
            const kr_status st = kr_tls_read(tls, buf, n, &r);
            if (st == KR_OK) return static_cast<int>(r);
            return st == KR_WANT_IO ? 0 : -1;
        }
        const int r = nb_recv(&s, buf, n);
        return r;
    }
    int escribir(const uint8_t* buf, size_t n) {
        if (tls != nullptr) {
            size_t w = 0;
            const kr_status st = kr_tls_write(tls, buf, n, &w);
            if (st == KR_OK) return static_cast<int>(w);
            return st == KR_WANT_IO ? 0 : -1;
        }
        return nb_send(&s, buf, n);
    }
};

// ---- Conexión con el relay -------------------------------------------------------------

void publicar_relay(EstadoRelay e) {
    Bloqueo b(&g->cs);
    if (g->vista.relay != e) {
        g->vista.relay = e;
        avisar();
    }
}

// Al perder la conexión, la sesión en curso termina en los dos extremos.
void fin_por_corte() {
    Bloqueo b(&g->cs);
    g->cola.clear();
    g->chats.clear();
    PostMessageW(g->ventana, g->mensaje, 8, 0);
    g->vista.relay = EstadoRelay::Esperando;
    for (auto& item : g->sessions) {
        auto* ctx = item.get();
        if (ctx->vista.rol == Rol::Ninguno) continue;
        ctx->vista.relay = EstadoRelay::Esperando;
        reset_session(ctx);
        poner_aviso(ctx, L"Se cortó la conexión con el servicio.");
    }
    avisar();
}

// Sin esperas de disco ni captura mientras se mantiene el bloqueo.
void service_sessions() {
    std::vector<Session*> pending;
    {
        Bloqueo lock(&g->cs);
        for (auto it = g->sessions.begin(); it != g->sessions.end();) {
            Session* ctx = it->get();
            if (ctx->requestPending) pending.push_back(ctx);
            if (ctx->vista.rol == Rol::Ninguno &&
                (!ctx->captura || WaitForSingleObject(ctx->captura, 0) == WAIT_OBJECT_0) &&
                WaitForSingleObject(ctx->fileThread, 0) == WAIT_OBJECT_0) it = g->sessions.erase(it);
            else ++it;
        }
    }
    for (auto* ctx : pending) prepare_request(ctx);
}

struct Procesador {
    bool bienvenido = false;
    uint32_t ping = 20, ownCode = 0;
    void fotograma(Session* ctx, const kr_msg_video& m) {
        if (ctx->dec == nullptr && (!m.keyframe || kr_decoder_open(&ctx->dec) != KR_OK)) return;
        kr_image img;
        if (kr_decoder_decode(ctx->dec, m.data, m.size, &img) != KR_OK || img.width == 0 || img.height == 0) return;
        ctx->decoded.width = img.width;
        ctx->decoded.height = img.height;
        ctx->decoded.sequence = m.sequence;
        ctx->decoded.bytes = static_cast<uint32_t>(m.size);
        ctx->decoded.pixels.assign(img.pixels, img.pixels + static_cast<size_t>(img.stride) * img.height);
        Bloqueo b(&ctx->cs_foto);
        std::swap(ctx->decoded, ctx->latest);
        if (!InterlockedExchange(&ctx->foto_avisada, 1) && !PostMessageW(g->ventana, g->mensaje, 1, ctx->vista.generation))
            InterlockedExchange(&ctx->foto_avisada, 0);
    }

    // false = el relay mandó algo inválido: se corta y se reconecta.
    bool procesar(uint8_t tipo, const std::vector<uint8_t>& c) {
        const uint8_t* d = c.empty() ? nullptr : c.data();
        switch (tipo) {
            case KR_FRAME_WELCOME: {
                kr_msg_welcome w;
                if (bienvenido || kr_msg_decode_welcome(d, c.size(), &w) != KR_OK) return false;
                bienvenido = true;
                ping = w.ping_interval;
                ownCode = w.code;
                publicar_relay(EstadoRelay::Conectado);
                return true;
            }
            case KR_FRAME_PING:
                return c.empty();
            case KR_FRAME_SESSION_REQUEST: {
                kr_msg_session_request m;
                if (!bienvenido || kr_msg_decode_session_request(d, c.size(), &m) != KR_OK) return false;
                Bloqueo b(&g->cs);
                if (!g->config.options.accept) {
                    encolar(nullptr, rechazo(m.session_id, KR_REJECT_BLOCKED));
                    return true;
                }
                if (m.access_proof_size) {
                    const ULONGLONG now = GetTickCount64();
                    uint8_t expected[32]{};
                    const bool enabled = !g->attempts.blocked(now) && m.target_code == ownCode &&
                        leer_vista().codigo == ownCode && load_access(g->config.carpeta, ownCode, expected);
                    const bool allowed = g->attempts.verify(now, enabled, expected, m.access_proof);
                    SecureZeroMemory(expected, sizeof expected);
                    SecureZeroMemory(m.access_proof, sizeof m.access_proof);
                    if (!allowed) {
                        encolar(nullptr, rechazo(m.session_id, KR_REJECT_WRONG_PASSWORD));
                        return true;
                    }
                }
                if (!(m.permissions & KR_PERM_VIEW) || m.target_code != ownCode) {
                    encolar(nullptr, rechazo(m.session_id, KR_REJECT_DECLINED));
                    return true;
                }
                auto* ctx = create_session(m.session_id);
                if (!ctx) {
                    encolar(nullptr, rechazo(m.session_id, KR_REJECT_BUSY));
                    return true;
                }
                ctx->vista.rol = m.access_proof_size ? Rol::Preparando : Rol::Preguntado;
                ctx->vista.quien = ancho(m.technician_name);
                ctx->vista.chatName = ancho(m.chat_name);
                ctx->vista.verified = m.verified == 1;
                ctx->vista.permisos = m.permissions & kSessionPermissions;
                ctx->flujoPedido = m.features;
                ctx->vista.features = m.features;  // informar el alcance del control antes de aceptar
                if (!(m.features & KR_FEATURE_FILES)) ctx->vista.permisos &= ~static_cast<uint32_t>(KR_PERM_FILES);
                avisar();
                return true;
            }
            case KR_FRAME_SESSION_ACCEPT: {
                kr_msg_session_accept m;
                if (kr_msg_decode_session_accept(d, c.size(), &m) != KR_OK) return false;
                Bloqueo b(&g->cs);
                auto* ctx = by_wire(m.session_id);
                if (!ctx) return true;
                if (ctx->vista.rol == Rol::Pidiendo) {
                    if (ctx->requestPending || !(m.granted_permissions & KR_PERM_VIEW) ||
                        (m.granted_permissions & ~kSessionPermissions)) return false;
                    ctx->vista.rol = Rol::Viendo;
                    ctx->vista.permisos = m.granted_permissions;
                    ctx->vista.features = m.features;
                    if (!(m.features & KR_FEATURE_FILES)) ctx->vista.permisos &= ~static_cast<uint32_t>(KR_PERM_FILES);
                    ctx->vista.platform = m.platform;
                    ctx->vista.quien = ancho(m.receiver_name);
                    ctx->vista.flujo = (m.features & KR_FEATURE_FLOW) != 0;
                    avisar();
                }
                return true;
            }
            case KR_FRAME_SESSION_REJECT: {
                kr_msg_session_reject m;
                if (kr_msg_decode_session_reject(d, c.size(), &m) != KR_OK) return false;
                Bloqueo b(&g->cs);
                auto* ctx = by_wire(m.session_id);
                if (!ctx) return true;
                if (ctx->vista.rol == Rol::Pidiendo) {
                    reset_session(ctx);
                    poner_aviso(ctx, texto_rechazo(m.reason));
                    avisar();
                }
                return true;
            }
            case KR_FRAME_INPUT: {
                kr_msg_input m{};
                if (kr_msg_decode_input(d, c.size(), &m) != KR_OK) return true;
                Bloqueo lock(&g->cs);
                auto* ctx = by_wire(m.session_id);
                if (!ctx) return true;
                if (ctx->vista.rol == Rol::Compartiendo && (ctx->vista.permisos & KR_PERM_CONTROL)) {
                    ctx->privacyLast = GetTickCount();
                    // INPUT puede viajar en el mismo segmento TCP que CLIPBOARD.
                    if (ctx->clipboardPending || ctx->writingClipboard) {
                        if (ctx->deferredInput.size() >= 256) return false;
                        ctx->deferredInput.push_back(m);
                    } else if (inject(ctx, m)) ctx->injected.record(m);
                }
                return true;
            }
            case KR_FRAME_MONITORS:
            case KR_FRAME_PRIVACY:
            case KR_FRAME_SYSTEM: {
                kr_msg_desktop m{};
                if (kr_msg_decode_desktop(tipo, d, c.size(), &m) != KR_OK) return false;
                Bloqueo lock(&g->cs);
                auto* ctx = by_wire(m.session_id);
                if (!ctx) return true;
                receive_desktop(ctx, tipo, m);
                return true;
            }
            case KR_FRAME_PRECHAT: {
                kr_msg_prechat m{};
                if (!bienvenido || kr_msg_decode_prechat(d, c.size(), &m) != KR_OK || m.peer == ownCode) return false;
                Bloqueo lock(&g->cs);
                if (g->chats.size() >= 128) return true;
                g->chats.push_back(m);
                if (g->chats.size() == 1) PostMessageW(g->ventana, g->mensaje, 7, 0);
                return true;
            }
            case KR_FRAME_SETTINGS: {
                kr_msg_settings m{};
                if (!bienvenido || kr_msg_decode_settings(d, c.size(), &m) != KR_OK) return false;
                Bloqueo lock(&g->cs);
                auto* ctx = by_wire(m.session_id);
                if (!ctx || !settings_allowed(ctx->vista) ||
                    (ctx->vista.rol == Rol::Compartiendo) != KR_SETTINGS_FROM_TECHNICIAN(m.op)) return true;
                if (ctx->settings.size() >= 32) return true;
                ctx->settings.push_back(m);
                if (ctx->settings.size() == 1) PostMessageW(g->ventana, g->mensaje, 6, ctx->vista.generation);
                return true;
            }
            case KR_FRAME_CHAT: {
                kr_msg_chat m{};
                if (kr_msg_decode_chat(d, c.size(), &m) != KR_OK) return false;
                Bloqueo lock(&g->cs);
                auto* ctx = by_wire(m.session_id);
                if (!ctx) return true;
                if (!chat_allowed(ctx->vista)) return true;
                if (ctx->chat.size() >= 64) return false;
                const std::string text(reinterpret_cast<const char*>(m.text), m.size);
                ctx->chat.push_back(ancho(text.c_str()));
                if (ctx->chat.size() == 1) PostMessageW(g->ventana, g->mensaje, 4, ctx->vista.generation);
                return true;
            }
            case KR_FRAME_FILE: {
                kr_msg_file m{};
                if (kr_msg_decode_file(d, c.size(), &m) != KR_OK) return false;
                Bloqueo lock(&g->cs);
                auto* ctx = by_wire(m.session_id);
                if (!ctx) return true;
                if (!file_frame_allowed(ctx->vista, m)) return true;
                if (ctx->incoming.size() >= 8) return false;
                ctx->incoming.push_back(c);
                SetEvent(ctx->fileEvent);
                return true;
            }
            case KR_FRAME_CLIPBOARD: {
                kr_msg_clipboard m{};
                if (kr_msg_decode_clipboard(d, c.size(), &m) != KR_OK) return true;
                Bloqueo lock(&g->cs);
                auto* ctx = by_wire(m.session_id);
                if (!ctx) return true;
                if (clipboard_allowed(ctx->vista)) {
                    if (m.size) ctx->clipboard.assign(reinterpret_cast<const char*>(m.text), m.size);
                    else ctx->clipboard.clear();
                    if (!ctx->clipboardPending) ctx->clipboardPending = PostMessageW(g->ventana, g->mensaje, 2, ctx->vista.generation) != 0;
                }
                return true;
            }
            case KR_FRAME_VIDEO_ACK: {
                kr_msg_video_ack m;
                if (kr_msg_decode_video_ack(d, c.size(), &m) != KR_OK) return false;
                Bloqueo b(&g->cs);
                auto* ctx = by_wire(m.session_id);
                if (!ctx) return true;
                if (ctx->vista.rol == Rol::Compartiendo && ctx->vista.flujo &&
                    (!ctx->hayAcuse || m.sequence > ctx->acuse)) {
                    ctx->privacyLast = GetTickCount();
                    ctx->acuse = m.sequence;
                    ctx->hayAcuse = true;
                    ctx->acuseTick = ctx->acuseLlegada = GetTickCount();
                }
                return true;
            }
            case KR_FRAME_CURSOR: {
                kr_msg_cursor m;
                if (kr_msg_decode_cursor(d, c.size(), &m) != KR_OK) return false;
                Bloqueo b(&g->cs);
                auto* ctx = by_wire(m.session_id);
                if (!ctx) return true;
                if (ctx->vista.rol == Rol::Viendo && ctx->vista.flujo) {
                    ctx->cursor = m;
                    ctx->hayCursor = true;
                    if (!ctx->cursorPending) ctx->cursorPending = PostMessageW(g->ventana, g->mensaje, 3, ctx->vista.generation) != 0;
                }
                return true;
            }
            case KR_FRAME_VIDEO: {
                kr_msg_video m;
                if (kr_msg_decode_video(d, c.size(), &m) != KR_OK) return false;
                Session* ctx;
                bool mostrar;
                {
                    Bloqueo b(&g->cs);
                    ctx = by_wire(m.session_id);
                    if (!ctx) return true;
                    mostrar = ctx->vista.rol == Rol::Viendo;
                }
                if (mostrar) fotograma(ctx, m);
                return true;
            }
            case KR_FRAME_CLOSE: {
                kr_msg_close m;
                if (kr_msg_decode_close(d, c.size(), &m) != KR_OK) return false;
                Bloqueo b(&g->cs);
                auto* ctx = by_wire(m.session_id);
                if (!ctx) return true;
                const Rol r = ctx->vista.rol;
                if (r != Rol::Ninguno) {
                    reset_session(ctx);
                    if (r == Rol::Preguntado) poner_aviso(ctx, L"La solicitud de asistencia se canceló.");
                    else if (m.reason == KR_CLOSE_ERROR) poner_aviso(ctx, L"Se cortó la conexión con el otro equipo.");
                    else poner_aviso(ctx, r == Rol::Compartiendo ? L"El técnico terminó la sesión."
                                                            : L"El otro equipo terminó la sesión.");
                    avisar();
                }
                return true;
            }
            default:
                return false;
        }
    }

};

// Una conexión completa. true si llegó a recibir WELCOME (para la espera del reintento).
bool conexion(const Identidad& id) {
    int error = 0;
    SOCKET s = conectar_socket(g->config.url, &g->cancelador, &error);
    if (s == INVALID_SOCKET) return false;
    const int enabled = 1;
    setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&enabled), sizeof enabled);
    WSAEVENT ev = WSACreateEvent();
    WSAEventSelect(s, ev, FD_READ | FD_WRITE | FD_CLOSE);  // también deja el socket no bloqueante
    Canal canal;
    canal.s = s;
    bool ok = true;
    if (g->config.url.https) {
        ok = kr_tls_client_new_ca(g->config.url.host.c_str(), g->config.ca_pem.c_str(), nb_send, nb_recv, &canal.s,
                                  &canal.tls) == KR_OK;
        const DWORD inicio = GetTickCount();
        kr_status st = KR_WANT_IO;
        while (ok && st == KR_WANT_IO) {
            st = kr_tls_handshake(canal.tls);
            if (st == KR_WANT_IO) {
                HANDLE hs[2] = {ev, g->parar};
                if (WaitForMultipleObjects(2, hs, FALSE, 100) == WAIT_OBJECT_0 + 1 ||
                    GetTickCount() - inicio > 15000) {
                    ok = false;
                }
                WSAResetEvent(ev);
            }
        }
        ok = ok && st == KR_OK;  // certificado inválido: no se envía el token
    }

    Procesador proc;
    if (ok) {
        kr_msg_hello h{};
        h.protocol_version = KR_PROTOCOL_VERSION;
        h.capabilities = KR_CAP_MULTI_SESSION | KR_CAP_PRECHAT;
        std::memcpy(h.device_token, id.token, KR_DEVICE_TOKEN_SIZE);
        std::snprintf(h.client_version, sizeof h.client_version, "%s", kr_version());
        Bloqueo b(&g->cs);
        g->cola.clear();
        g->cola.push_front(Salida{mensaje(KR_FRAME_HELLO, h, kr_msg_encode_hello), false});
        SecureZeroMemory(h.device_token, sizeof h.device_token);
    }

    LectorTramas lector;
    std::vector<uint8_t> enviando;
    uint32_t enviando_video = 0;
    size_t enviado = 0;
    const DWORD inicio = GetTickCount();
    DWORD ultimo_rx = inicio, ultimo_ping = inicio;
    std::vector<uint8_t> buf(65536);
    while (ok && WaitForSingleObject(g->parar, 0) == WAIT_TIMEOUT) {
        service_sessions();
        // Escribir todo lo posible.
        for (;;) {
            if (enviado >= enviando.size()) {
                Bloqueo b(&g->cs);
                if (enviando_video) if (auto* owner = lookup(enviando_video)) --owner->videos;
                enviando_video = 0;
                if (!enviando.empty() && (enviando[3] == KR_FRAME_SESSION_REQUEST || enviando[3] == KR_FRAME_HELLO))
                    SecureZeroMemory(enviando.data(), enviando.size());
                enviando.clear();
                enviado = 0;
                if (g->cola.empty()) break;
                enviando = std::move(g->cola.front().datos);
                enviando_video = g->cola.front().video ? g->cola.front().generation : 0;
                g->cola.pop_front();
            }
            const int w = canal.escribir(enviando.data() + enviado, enviando.size() - enviado);
            if (w < 0) ok = false;
            if (w <= 0) break;
            enviado += static_cast<size_t>(w);
        }
        // Leer todo lo disponible.
        for (int vueltas = 0; ok && vueltas < 64; ++vueltas) {
            const int r = canal.leer(buf.data(), buf.size());
            if (r < 0) ok = false;
            if (r <= 0) break;
            ultimo_rx = GetTickCount();
            if (!lector.agregar(buf.data(), static_cast<size_t>(r))) ok = false;
            uint8_t tipo = 0;
            std::vector<uint8_t> carga;
            while (ok && lector.siguiente(&tipo, &carga)) {
                ok = proc.procesar(tipo, carga);
                if (tipo == KR_FRAME_SESSION_REQUEST && !carga.empty()) SecureZeroMemory(carga.data(), carga.size());
            }
            if (lector.error()) ok = false;
        }


        const DWORD ahora = GetTickCount();
        if (!proc.bienvenido && ahora - inicio > kEsperaWelcomeMs) ok = false;  // token rechazado
        if (proc.bienvenido && ahora - ultimo_ping >= proc.ping * 1000) {
            Bloqueo b(&g->cs);
            encolar(nullptr, armar_trama(KR_FRAME_PING, nullptr, 0));
            ultimo_ping = ahora;
        }
        if (proc.bienvenido && ahora - ultimo_rx > proc.ping * 3000) ok = false;  // relay mudo
        if (!ok) break;
        HANDLE hs[3] = {ev, g->hay_salida, g->parar};
        WaitForMultipleObjects(3, hs, FALSE, 200);
        WSAResetEvent(ev);
    }
    SecureZeroMemory(buf.data(), buf.size());
    kr_tls_free(canal.tls);
    g->cancelador.desactivar();
    closesocket(s);
    WSACloseEvent(ev);
    return proc.bienvenido;
}

#include "transfer_worker.inc"

unsigned __stdcall hilo_relay(void*) {
    // El relay solo acepta equipos dados de alta: se espera a que el panel confirme el ID.
    Identidad id;
    for (;;) {
        if (WaitForSingleObject(g->parar, 0) != WAIT_TIMEOUT) return 0;
        if (leer_vista().estado == Estado::EnLinea && cargar_identidad(g->config.carpeta, &id) == Carga::Ok) break;
        WaitForSingleObject(g->parar, 1000);
    }
    DWORD espera = 2;
    while (WaitForSingleObject(g->parar, 0) == WAIT_TIMEOUT) {
        publicar_relay(EstadoRelay::Conectando);
        const bool bienvenido = conexion(id);
        fin_por_corte();
        publicar_relay(EstadoRelay::Esperando);
        espera = bienvenido ? 2 : (espera * 2 > 30 ? 30 : espera * 2);
        WaitForSingleObject(g->parar, espera * 1000);
    }
    borrar(&id);
    return 0;
}

}  // namespace

// ---- API --------------------------------------------------------------------------------

bool iniciar_sesiones(const ConfigSesiones& config, HWND ventana, UINT mensaje_aviso) {
    if (g != nullptr || (config.options.fps != 15 && config.options.fps != 20 && config.options.fps != 30 &&
                         config.options.fps != 60) ||
        config.options.kbps < 500 || config.options.kbps > 16000) return false;
    g = new Compartido();
    InitializeCriticalSection(&g->cs);
    g->config = config;
    g->ventana = ventana;
    g->mensaje = mensaje_aviso;
    g->parar = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g->hay_salida = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g->privacyStop = CreateEventW(nullptr, TRUE, TRUE, nullptr);
    if (!g->parar || !g->hay_salida || !g->privacyStop) return false;
    g->hilo = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, hilo_relay, nullptr, 0, nullptr));
    return g->hilo != nullptr;
}

void detener_sesiones(DWORD espera_ms) {
    if (g == nullptr) return;
    terminar_sesiones();
    if (g->hilo) WaitForSingleObject(g->hilo, 300);
    SetEvent(g->parar);
    g->cancelador.cancelar();
    if (g->hilo && WaitForSingleObject(g->hilo, espera_ms) != WAIT_OBJECT_0) return;
    terminar_sesiones();
    SetEvent(g->privacyStop);
    if (g->privacyThread) {
        if (WaitForSingleObject(g->privacyThread, espera_ms) != WAIT_OBJECT_0) return;
        CloseHandle(g->privacyThread);
        g->privacyThread = nullptr;
    }
    for (auto& item : g->sessions) {
        if (item->captura && WaitForSingleObject(item->captura, espera_ms) != WAIT_OBJECT_0) return;
        if (WaitForSingleObject(item->fileThread, espera_ms) != WAIT_OBJECT_0) return;
    }
    if (g->hilo) CloseHandle(g->hilo);
    CloseHandle(g->privacyStop);
    CloseHandle(g->parar);
    CloseHandle(g->hay_salida);
    DeleteCriticalSection(&g->cs);
    delete g;
    g = nullptr;
}

EstadoSesion leer_sesion() {
    if (g == nullptr) return EstadoSesion();
    Bloqueo b(&g->cs);
    for (auto& item : g->sessions)
        if (item->vista.rol != Rol::Ninguno) return item->vista;
    return g->vista;
}

std::vector<EstadoSesion> leer_sesiones() {
    std::vector<EstadoSesion> result;
    if (!g) return result;
    Bloqueo lock(&g->cs);
    for (auto& item : g->sessions)
        if (item->vista.rol != Rol::Ninguno) result.push_back(item->vista);
    return result;
}

bool leer_sesion(uint32_t generation, EstadoSesion& out) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (ctx) out = ctx->vista;
    return ctx != nullptr;
}

bool take_ended(EstadoSesion& out) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    if (g->ended.empty()) return false;
    out = std::move(g->ended.front());
    g->ended.pop_front();
    return true;
}

uint32_t pedir_sesion(uint32_t codigo, const char* password, size_t size) {
    if (!g || size > 128 || (size && !password) || codigo < 100000000 || codigo > 999999999) return 0;
    Bloqueo lock(&g->cs);
    if (g->vista.relay != EstadoRelay::Conectado) return 0;
    for (auto& item : g->sessions) {
        const auto& state = item->vista;
        if (state.otro == codigo && (state.rol == Rol::Pidiendo || state.rol == Rol::Viendo))
            return state.generation;
    }
    SessionId wire{};
    if (kr_random_bytes(wire.data(), wire.size()) != KR_OK) return 0;
    auto* ctx = create_session(wire.data());
    if (!ctx) return 0;
    ctx->vista.rol = Rol::Pidiendo;
    ctx->vista.otro = codigo;
    ctx->vista.permisos = kSessionPermissions;
    if (size) std::memcpy(ctx->password, password, size);
    ctx->passwordSize = size;
    ctx->requestPending = true;
    SetEvent(g->hay_salida);
    avisar();
    return ctx->vista.generation;
}

void responder_solicitud(uint32_t permissions, uint32_t generation) {
    if (!g) return;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return;
    if (ctx->vista.rol != Rol::Preguntado || generation != ctx->vista.generation) return;
    ctx->vista.permisos &= permissions;
    if (ctx->vista.permisos & KR_PERM_VIEW) ctx->vista.rol = Rol::Preparando;
    else {
        encolar(ctx, rechazo(ctx->sesion, KR_REJECT_DECLINED));
        reset_session(ctx);
    }
    avisar();
}

void start_sharing(uint32_t generation) {
    if (!g) return;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return;
    {
        if (ctx->vista.rol != Rol::Preparando || generation != ctx->vista.generation) return;
        kr_msg_session_accept m{};
        std::memcpy(m.session_id, ctx->sesion, KR_SESSION_ID_SIZE);
        m.granted_permissions = ctx->vista.permisos;
        m.platform = KR_PLATFORM_WINDOWS;
        m.features = ctx->flujoPedido;  // esta versión entiende todo lo que conoce el motor
        ctx->vista.flujo = (m.features & KR_FEATURE_FLOW) != 0;
        ctx->vista.features = m.features;
        ctx->hayAcuse = false;
        encolar(ctx, mensaje(KR_FRAME_SESSION_ACCEPT, m, kr_msg_encode_session_accept));
        ctx->vista.rol = Rol::Compartiendo;
        if (clipfiles_allowed(ctx->vista)) {
            ctx->fileSequence = GetClipboardSequenceNumber();
            SetEvent(ctx->fileEvent);
        }
        refresh_screens(ctx);
        InterlockedExchange(&ctx->capturando, 1);
        avisar();
    }
    iniciar_captura(ctx);
}

bool send_input(kr_msg_input event, uint32_t generation) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return false;
    if (ctx->vista.rol != Rol::Viendo || ctx->vista.generation != generation ||
        !(ctx->vista.permisos & KR_PERM_CONTROL)) return false;
    if (g->cola.size() >= 512) {
        terminar_sesion(generation);  // una red detenida no debe acumular acciones para ejecutarlas más tarde
        return false;
    }
    std::memcpy(event.session_id, ctx->sesion, sizeof event.session_id);
    auto frame = mensaje(KR_FRAME_INPUT, event, kr_msg_encode_input);
    if (frame.empty()) return false;
    encolar(ctx, std::move(frame));
    return true;
}

void send_clipboard(const std::string& text, uint32_t generation) {
    if (!g || text.size() > KR_MAX_CLIPBOARD_TEXT) return;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return;
    if (!clipboard_allowed(ctx->vista) || ctx->vista.generation != generation) return;
    kr_msg_clipboard m{};
    std::memcpy(m.session_id, ctx->sesion, sizeof m.session_id);
    m.text = reinterpret_cast<const uint8_t*>(text.data());
    m.size = text.size();
    std::vector<uint8_t> bytes(text.size() + 32);
    size_t n = 0;
    if (kr_msg_encode_clipboard(&m, bytes.data(), bytes.size(), &n) != KR_OK) return;
    if (!g->cola.empty() && g->cola.back().generation == generation && g->cola.back().datos[3] == KR_FRAME_CLIPBOARD) g->cola.pop_back();
    if (g->cola.size() >= 512) { terminar_sesion(generation); return; }
    encolar(ctx, armar_trama(KR_FRAME_CLIPBOARD, bytes.data(), n));
}

bool take_clipboard(std::string& text, uint32_t generation) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return false;
    if (!clipboard_allowed(ctx->vista) || ctx->vista.generation != generation || !ctx->clipboardPending) return false;
    text.swap(ctx->clipboard);
    ctx->clipboard.clear();
    ctx->clipboardPending = false;
    ctx->writingClipboard = true;
    return true;
}

void terminar_sesiones() {
    if (!g) return;
    Bloqueo lock(&g->cs);
    for (auto& item : g->sessions) terminar_sesion(item->vista.generation);
}

void terminar_sesion(uint32_t generation) {
    if (g == nullptr) return;
    {
        Bloqueo b(&g->cs);
        auto* ctx = lookup(generation);
        if (!ctx) return;
        switch (ctx->vista.rol) {
            case Rol::Ninguno: return;
            case Rol::Pidiendo:
                if (!ctx->requestPending) encolar(ctx, cierre(ctx->sesion, KR_CLOSE_USER));
                break;
            case Rol::Preparando:
            case Rol::Preguntado: encolar(ctx, rechazo(ctx->sesion, KR_REJECT_DECLINED)); break;
            default: encolar(ctx, cierre(ctx->sesion, KR_CLOSE_USER)); break;
        }
        reset_session(ctx);
        avisar();
    }
}

void finish_clipboard(uint32_t generation, bool success) {
    if (!g) return;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return;
    if (generation != ctx->vista.generation || !ctx->writingClipboard) return;
    ctx->writingClipboard = false;
    if (ctx->clipboardPending) return;
    if (success && ctx->vista.rol == Rol::Compartiendo && (ctx->vista.permisos & KR_PERM_CONTROL)) {
        for (const auto& m : ctx->deferredInput) if (inject(ctx, m)) ctx->injected.record(m);
    } else if (!ctx->deferredInput.empty()) ctx->injected.release([ctx](const kr_msg_input& key) { inject(ctx, key); });
    ctx->deferredInput.clear();
}

bool update_session_options(SessionOptions options) {
    if (!g || (options.fps != 15 && options.fps != 20 && options.fps != 30 && options.fps != 60) ||
        options.kbps < 500 || options.kbps > 16000) return false;
    Bloqueo lock(&g->cs);
    const bool changed = g->config.options.privacyMode != options.privacyMode;
    g->config.options = options;
    for (auto& item : g->sessions) {
        auto* ctx = item.get();
        if (changed && ctx->vista.rol == Rol::Compartiendo && desktop_allowed(ctx->vista, KR_FRAME_PRIVACY)) {
            ctx->privacyRequested = false;
            ctx->vista.privacy = KR_PRIVACY_OFF;
            desktop_result(ctx, KR_FRAME_PRIVACY, options.privacyMode ? KR_PRIVACY_OFF : KR_PRIVACY_DENIED);
        }
        if (!options.accept && (ctx->vista.rol == Rol::Preguntado || ctx->vista.rol == Rol::Preparando)) {
            encolar(ctx, rechazo(ctx->sesion, KR_REJECT_BLOCKED));
            reset_session(ctx);
            avisar();
        }
    }
    return true;
}

void video_shown(uint64_t sequence, uint32_t generation) {
    if (!g) return;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return;
    if (ctx->vista.rol != Rol::Viendo || !ctx->vista.flujo || generation != ctx->vista.generation) return;
    kr_msg_video_ack m{};
    std::memcpy(m.session_id, ctx->sesion, KR_SESSION_ID_SIZE);
    m.sequence = sequence;
    encolar(ctx, mensaje(KR_FRAME_VIDEO_ACK, m, kr_msg_encode_video_ack));
}

bool remote_cursor(kr_msg_cursor& cursor, uint32_t generation) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return false;
    ctx->cursorPending = false;
    if (ctx->vista.rol != Rol::Viendo || !ctx->hayCursor || generation != ctx->vista.generation) return false;
    cursor = ctx->cursor;
    return true;
}

void latest_frame(ViewerFrame& visible, uint32_t generation) {
    if (!g) return;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return;
    if (ctx->vista.rol != Rol::Viendo || generation != ctx->vista.generation) { visible = {}; return; }
    Bloqueo frame(&ctx->cs_foto);
    if (InterlockedExchange(&ctx->foto_avisada, 0)) std::swap(visible, ctx->latest);
}

bool take_finished(FinishedSession& out) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    if (g->finished.empty()) return false;
    out = std::move(g->finished.front());
    g->finished.pop_front();
    return true;
}

bool send_chat(const std::string& text, uint32_t generation) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return false;
    if (generation != ctx->vista.generation || !chat_allowed(ctx->vista) || g->cola.size() >= 512) return false;
    kr_msg_chat m{};
    std::memcpy(m.session_id, ctx->sesion, sizeof m.session_id);
    m.text = reinterpret_cast<const uint8_t*>(text.data());
    m.size = text.size();
    uint8_t buf[KR_MAX_CHAT_PAYLOAD];
    size_t n = 0;
    if (kr_msg_encode_chat(&m, buf, sizeof buf, &n) != KR_OK) return false;
    encolar(ctx, armar_trama(KR_FRAME_CHAT, buf, n));
    return true;
}

bool take_chat(std::wstring& text, uint32_t generation) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return false;
    if (generation != ctx->vista.generation || !chat_allowed(ctx->vista) || ctx->chat.empty()) return false;
    text.swap(ctx->chat.front());
    ctx->chat.pop_front();
    return true;
}

bool paste_files(uint32_t generation, std::vector<std::wstring> paths, const kr_msg_input* click) {
    if (!g || paths.empty() || paths.size() > transfer::maxEntries) return false;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx || !clipfiles_allowed(ctx->vista) || ctx->vista.rol != Rol::Viendo ||
        !(ctx->vista.permisos & KR_PERM_CONTROL) || ctx->vista.clipFiles.busy || !ctx->paste.empty()) return false;
    ctx->paste = std::move(paths);
    ctx->pasteClick = click ? *click : kr_msg_input{};
    ctx->vista.clipFiles = {L"Preparando archivos", true};
    SetEvent(ctx->fileEvent);
    return true;
}

void cancel_paste(uint32_t generation) {
    if (!g) return;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (ctx && ctx->vista.clipFiles.busy) {
        ctx->cancelPaste = true;
        SetEvent(ctx->fileEvent);
    }
}

bool manager_request(uint32_t generation, const transfer::Request& request) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx || !manager_allowed(ctx->vista) || ctx->vista.rol != Rol::Viendo ||
        ctx->commands.size() >= 16) return false;
    if (ctx->vista.clipFiles.busy && request.op == KR_FILE_RELEASE) {
        for (auto it = ctx->commands.begin(); it != ctx->commands.end(); ++it) {
            if (it->id == request.id && (it->op == KR_FILE_BEGIN || it->op == KR_FILE_GET)) {
                ctx->replies.push_back({it->id, it->op, L"Transferencia cancelada", {}});
                ctx->commands.erase(it);
                return true;
            }
        }
    }
    ctx->commands.push_back(request);
    SetEvent(ctx->fileEvent);
    return true;
}

void manager_progress(uint32_t generation, transfer::Progress& progress) {
    if (!g) return;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (ctx && ctx->vista.rol == Rol::Viendo && manager_allowed(ctx->vista)) progress = ctx->managerProgress;
}

bool manager_reply(uint32_t generation, transfer::Reply& reply) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx || ctx->replies.empty() || !manager_allowed(ctx->vista)) return false;
    reply = std::move(ctx->replies.front());
    ctx->replies.pop_front();
    return true;
}

bool send_files(std::vector<std::wstring> paths, uint32_t generation) {
    if (!g || paths.empty() || paths.size() > transfer::maxEntries) return false;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return false;
    if (generation != ctx->vista.generation || !files_allowed(ctx->vista) || ctx->progress[1].id) return false;
    ctx->paths = std::move(paths);
    ctx->progress[1] = {L"", L"Preparando envío", 0, 0, UINT32_MAX, GetTickCount64()};
    progress_changed(ctx);
    SetEvent(ctx->fileEvent);
    return true;
}

void cancel_file(bool sending, uint32_t id, uint32_t generation) {
    if (!g || !id) return;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return;
    if (generation != ctx->vista.generation || !files_allowed(ctx->vista) || ctx->progress[sending].id != id) return;
    ctx->cancel[sending] = id;
    SetEvent(ctx->fileEvent);
}

bool file_progress(transfer::Progress& sending, transfer::Progress& receiving, uint32_t generation) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return false;
    if (generation != ctx->vista.generation || !files_allowed(ctx->vista)) return false;
    sending = ctx->progress[1];
    receiving = ctx->progress[0];
    ctx->progressPending = false;
    return true;
}

void displays_changed() {
    if (!g) return;
    Bloqueo lock(&g->cs);
    for (auto& item : g->sessions) {
        auto* ctx = item.get();
        if (ctx->vista.rol != Rol::Compartiendo) continue;
        if (ctx->privacyRequested) privacy_request(ctx, KR_PRIVACY_DISABLE);
        ctx->injected.release([ctx](const kr_msg_input& key) { inject(ctx, key); });
        ctx->deferredInput.clear();
        refresh_screens(ctx);
    }

}

bool send_desktop(uint32_t generation, uint32_t op, uint32_t index, uint32_t revision) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx) return false;
    const auto& state = ctx->vista;
    if (state.rol != Rol::Viendo || generation != state.generation) return false;
    uint8_t type;
    if (op == KR_MONITOR_SELECT) {
        if (!valid_selection(state.screens, index, revision)) return false;
        type = KR_FRAME_MONITORS;
    } else if (op == KR_PRIVACY_ENABLE || op == KR_PRIVACY_DISABLE || op == KR_PRIVACY_KEEPALIVE) {
        if (op == KR_PRIVACY_KEEPALIVE && state.privacy != KR_PRIVACY_ON) return false;
        type = KR_FRAME_PRIVACY;
    } else if (op == KR_SYSTEM_LOCK || op == KR_SYSTEM_LOGOFF) type = KR_FRAME_SYSTEM;
    else return false;
    if (!desktop_allowed(state, type)) return false;
    kr_msg_desktop m{};
    m.op = op;
    m.selected = index;
    m.revision = revision;
    return queue_desktop(ctx, type, m);
}

bool send_settings(uint32_t generation, kr_msg_settings message) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx || !settings_allowed(ctx->vista) || g->cola.size() >= 512 ||
        (ctx->vista.rol == Rol::Viendo) != KR_SETTINGS_FROM_TECHNICIAN(message.op)) return false;
    std::memcpy(message.session_id, ctx->sesion, sizeof message.session_id);
    uint8_t buf[KR_MAX_SETTINGS_PAYLOAD];
    size_t n = 0;
    if (kr_msg_encode_settings(&message, buf, sizeof buf, &n) != KR_OK) return false;
    encolar(ctx, armar_trama(KR_FRAME_SETTINGS, buf, n));
    SecureZeroMemory(buf, sizeof buf);
    SecureZeroMemory(&message, sizeof message);  // ACCESS lleva la contraseña
    return true;
}

bool take_settings(uint32_t generation, kr_msg_settings& message) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    auto* ctx = lookup(generation);
    if (!ctx || !settings_allowed(ctx->vista) || ctx->settings.empty()) return false;
    message = ctx->settings.front();
    ctx->settings.pop_front();
    return true;
}

bool send_prechat(const kr_msg_prechat& message) {
    // 055: el nombre para el chat lo elige el emisor; la marca de verificado solo la pone el relay.
    if (!g || message.verified || message.op > KR_PRE_CLOSE) return false;
    Bloqueo lock(&g->cs);
    if (g->vista.relay != EstadoRelay::Conectado || g->cola.size() >= 512) return false;
    uint8_t buf[KR_MAX_PRECHAT_PAYLOAD];
    size_t n = 0;
    if (kr_msg_encode_prechat(&message, buf, sizeof buf, &n) != KR_OK) return false;
    encolar(nullptr, armar_trama(KR_FRAME_PRECHAT, buf, n));
    return true;
}

bool take_prechat(kr_msg_prechat& message) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    if (g->chats.empty()) return false;
    message = g->chats.front();
    g->chats.pop_front();
    return true;
}

void set_chat_name(const std::string& name) {
    // Recortar sin partir un carácter UTF-8.
    size_t size = std::min<size_t>(name.size(), 128);
    while (size && size < name.size() && (static_cast<unsigned char>(name[size]) & 0xc0) == 0x80) --size;
    AcquireSRWLockExclusive(&chatNameLock);
    SecureZeroMemory(chatNameValue, sizeof chatNameValue);
    std::memcpy(chatNameValue, name.data(), size);
    ReleaseSRWLockExclusive(&chatNameLock);
}

std::string chat_name() {
    AcquireSRWLockShared(&chatNameLock);
    std::string value(chatNameValue);
    ReleaseSRWLockShared(&chatNameLock);
    return value;
}
