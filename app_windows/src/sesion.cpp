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
#include "transfer.h"
#include "trabajador.h"
#include "escala.h"
#include "flujo.h"

#include <process.h>

#include <cstdio>
#include <deque>

#ifdef KAIROS_TEST_CAPTURE
// El relay simulado nunca captura el escritorio de quien ejecuta las pruebas.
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
};

struct Compartido {
    CRITICAL_SECTION cs;  // vista, sesion, cola
    EstadoSesion vista;
    uint8_t sesion[KR_SESSION_ID_SIZE] = {};
    std::deque<Salida> cola;
    int videos = 0;
    AccessAttempts attempts;
    Pressed injected;
    kr_rect desktop{}, area{};
    uint32_t captureRevision = 0;
    HANDLE privacyStop = nullptr, privacyThread = nullptr;
    DWORD privacyLast = 0;
    bool privacyRunning = false;  // protegido por cs, incluye el arranque y la limpieza
    std::deque<SessionId> finished;
    std::deque<std::wstring> chat;
    HANDLE fileThread = nullptr, fileEvent = nullptr;
    std::deque<std::vector<uint8_t>> incoming;
    std::vector<std::wstring> paths;
    transfer::Progress progress[2];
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

    ConfigSesiones config;
    HWND ventana = nullptr;
    UINT mensaje = 0;
    HANDLE parar = nullptr;
    HANDLE hay_salida = nullptr;
    HANDLE hilo = nullptr;
    HANDLE captura = nullptr;
    volatile LONG capturando = 0;
    Cancelador cancelador;
};

Compartido* g = nullptr;

struct Bloqueo {
    explicit Bloqueo(CRITICAL_SECTION* c) : cs(c) { EnterCriticalSection(cs); }
    ~Bloqueo() { LeaveCriticalSection(cs); }
    CRITICAL_SECTION* cs;
};

void avisar() { PostMessageW(g->ventana, g->mensaje, 0, 0); }

std::wstring ancho(const char* s) {
    const int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    if (n <= 1) return std::wstring();
    std::wstring w(static_cast<size_t>(n - 1), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s, -1, &w[0], n);
    return w;
}

// ---- Cola de salida (con g->cs tomado) --------------------------------------------------

void encolar(std::vector<uint8_t> datos, bool video = false) {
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
    g->cola.insert(pos, Salida{std::move(datos), video});
    if (video) ++g->videos;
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

void poner_aviso(const std::wstring& texto) {
    g->vista.aviso = texto;
    ++g->vista.avisos;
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

bool inject(const kr_msg_input& m) {
#ifdef KAIROS_TEST_CAPTURE
    return test_inject(m);
#else
    INPUT events[128];
    const UINT count = build_inputs(m, events, g->area, g->desktop);
    return count && SendInput(count, events, sizeof(INPUT)) == count;
#endif
}

#include "desktop.inc"

// Todos los caminos de cierre pasan por aquí con g->cs tomado, incluso los cortes de red.
void reset_session() {
    // Evitar acciones, imágenes y texto atrasados después de Finalizar o de un corte.
    for (auto it = g->cola.begin(); it != g->cola.end();) {
        const uint8_t type = it->datos[3];
        if (it->video || type == KR_FRAME_INPUT || type == KR_FRAME_CLIPBOARD || type == KR_FRAME_VIDEO_ACK ||
            type == KR_FRAME_CURSOR || type == KR_FRAME_CHAT || type == KR_FRAME_FILE ||
            type == KR_FRAME_MONITORS || type == KR_FRAME_PRIVACY || type == KR_FRAME_SYSTEM) {
            if (it->video) --g->videos;
            it = g->cola.erase(it);
        } else ++it;
    }
    if (g->vista.rol == Rol::Viendo) {
        SessionId id{};
        std::memcpy(id.data(), g->sesion, id.size());
        g->finished.push_back(id);
    }
    g->chat.clear();
    g->incoming.clear();
    g->paths.clear();
    g->cancel[0] = g->cancel[1] = 0;
    g->progress[0] = g->progress[1] = {};
    g->progressPending = false;
    SetEvent(g->privacyStop);
    g->vista.screens = {};
    g->vista.privacy = KR_PRIVACY_OFF;
    g->vista.features = 0;
    SetEvent(g->fileEvent);
    g->vista.rol = Rol::Ninguno;
    g->vista.permisos = 0;
    g->vista.platform = KR_PLATFORM_UNSPECIFIED;
    g->vista.flujo = false;
    g->flujoPedido = 0;
    g->hayAcuse = false;
    g->hayCursor = false;
    g->injected.release(inject);
    g->clipboard.clear();
    g->clipboardPending = g->writingClipboard = false;
    g->deferredInput.clear();
    SecureZeroMemory(g->password, sizeof g->password);
    g->passwordSize = 0;
    g->requestPending = false;
    InterlockedExchange(&g->capturando, 0);
}

// El hilo del relay deriva la prueba sin retener el bloqueo ni detener la interfaz.
void prepare_request() {
    kr_msg_session_request m{};
    char password[128];
    size_t size;
    uint32_t generation;
    {
        Bloqueo lock(&g->cs);
        if (!g->requestPending) return;
        generation = g->vista.generation;
        m.target_code = g->vista.otro;
        m.permissions = kSessionPermissions;
        m.features = KR_FEATURES_KNOWN;
        std::memcpy(m.session_id, g->sesion, sizeof m.session_id);
        size = g->passwordSize;
        std::memcpy(password, g->password, size);
        SecureZeroMemory(g->password, sizeof g->password);
        g->passwordSize = 0;
    }
    const bool ok = !size || kr_access_proof(password, size, m.target_code, m.access_proof) == KR_OK;
    SecureZeroMemory(password, sizeof password);
    m.access_proof_size = size ? 32u : 0u;
    Bloqueo lock(&g->cs);
    if (g->requestPending && generation == g->vista.generation) {
        auto frame = ok ? mensaje(KR_FRAME_SESSION_REQUEST, m, kr_msg_encode_session_request) : std::vector<uint8_t>();
        g->requestPending = false;
        if (frame.empty()) {
            reset_session();
            poner_aviso(L"No se pudo preparar la solicitud.");
            avisar();
        } else encolar(std::move(frame));
    }
    SecureZeroMemory(&m, sizeof m);
}

// ---- Captura (equipo asistido) ------------------------------------------------------------

void fin_por_error_local(const wchar_t* texto) {
    Bloqueo b(&g->cs);
    if (g->vista.rol != Rol::Compartiendo) return;
    encolar(cierre(g->sesion, KR_CLOSE_ERROR));
    reset_session();
    poner_aviso(texto);
    avisar();
}

unsigned __stdcall hilo_captura(void*) {
    uint8_t sesion[KR_SESSION_ID_SIZE];
    bool flujo;
    {
        Bloqueo b(&g->cs);
        std::memcpy(sesion, g->sesion, sizeof sesion);
        flujo = g->vista.flujo;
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
    while (InterlockedCompareExchange(&g->capturando, 1, 1) == 1 && WaitForSingleObject(g->parar, 0) == WAIT_TIMEOUT) {
        const DWORD t0 = GetTickCount();
        uint32_t requested;
        kr_rect area;
        bool room, frenado = false, recuperar = false;
        SessionOptions options;
        {
            Bloqueo lock(&g->cs);
            requested = g->captureRevision;
            area = g->area;
            room = g->videos < kMaxVideosEnCola;
            if (flujo && g->hayAcuse && (!hayAcuseVisto || g->acuse > acuseVisto)) {
                control.acuse(g->acuse, g->acuseLlegada);
                acuseVisto = g->acuse;
                hayAcuseVisto = true;
            }
            if (flujo && room && secuencia > 0) {
                // secuencia es la del próximo VIDEO; los enviados sin acuse son los posteriores al confirmado.
                const uint64_t sinAcuse = g->hayAcuse ? secuencia - 1 - g->acuse : secuencia;
                const uint64_t masViejo = g->hayAcuse ? g->acuse + 1 : 0;
                const DWORD edad = sinAcuse ? t0 - envios[masViejo % kEnvios] : 0;
                if (sinAcuse >= kVentanaMax || (sinAcuse >= kVentanaMin && edad >= control.plazoMs())) {
                    const DWORD desde = g->hayAcuse ? g->acuseTick : ultimo_envio;
                    room = t0 - desde >= kSinAcuseMs;
                    frenado = !room;
                    if (room) g->acuseTick = t0;  // un solo cuadro extra por plazo
                    // Nada confirmado en mucho tiempo: el relay pudo descartar cuadros; el próximo va completo.
                    recuperar = room && t0 - (g->hayAcuse ? g->acuseLlegada : ultimo_envio) >= kRecuperarMs;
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
                fin_por_error_local(L"No se pudo capturar la pantalla de este equipo.");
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
                    if (g->vista.rol == Rol::Compartiendo && revision == g->captureRevision && !t.empty()) {
                        encolar(std::move(t));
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
                    fin_por_error_local(L"No se pudo preparar el video de la pantalla.");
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
                    fin_por_error_local(L"No se pudo reducir el escritorio virtual.");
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
                        if (g->vista.rol == Rol::Compartiendo && revision == g->captureRevision)
                            encolar(std::move(t), true);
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

void esperar_captura() {
    if (g->privacyThread) {
        SetEvent(g->privacyStop);
        WaitForSingleObject(g->privacyThread, INFINITE);
        CloseHandle(g->privacyThread);
        g->privacyThread = nullptr;
    }
    if (g->captura != nullptr) {
        WaitForSingleObject(g->captura, INFINITE);
        CloseHandle(g->captura);
        g->captura = nullptr;
    }
}

// Solo desde el hilo de la interfaz (o al terminar): espera al hilo anterior antes de crear otro.
void iniciar_captura() {
    g->captura = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, hilo_captura, nullptr, 0, nullptr));
    if (g->captura == nullptr) fin_por_error_local(L"No se pudo iniciar la captura de pantalla.");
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
    g->videos = 0;
    if (g->vista.rol != Rol::Ninguno) {
        const bool habia_sesion = g->vista.rol != Rol::Pidiendo && g->vista.rol != Rol::Preguntado;
        reset_session();
        poner_aviso(habia_sesion ? L"Se cortó la conexión: la sesión terminó." : L"Se cortó la conexión con el servicio.");
        avisar();
    }
}

struct Procesador {
    bool bienvenido = false;
    uint32_t ping = 20, ownCode = 0;
    kr_decoder* dec = nullptr;
    ViewerFrame decoded;

    ~Procesador() { kr_decoder_close(dec); }

    bool es_mia(const uint8_t* sesion) const { return std::memcmp(sesion, g->sesion, KR_SESSION_ID_SIZE) == 0; }

    void fotograma(const kr_msg_video& m) {
        if (dec == nullptr && (!m.keyframe || kr_decoder_open(&dec) != KR_OK)) return;
        kr_image img;
        if (kr_decoder_decode(dec, m.data, m.size, &img) != KR_OK || img.width == 0 || img.height == 0) return;
        decoded.width = img.width;
        decoded.height = img.height;
        decoded.sequence = m.sequence;
        decoded.bytes = static_cast<uint32_t>(m.size);
        decoded.pixels.assign(img.pixels, img.pixels + static_cast<size_t>(img.stride) * img.height);
        Bloqueo b(&g->cs_foto);
        std::swap(decoded, g->latest);
        if (!InterlockedExchange(&g->foto_avisada, 1) && !PostMessageW(g->ventana, g->mensaje, 1, 0))
            InterlockedExchange(&g->foto_avisada, 0);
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
                    encolar(rechazo(m.session_id, KR_REJECT_BLOCKED));
                    return true;
                }
                if (g->vista.rol != Rol::Ninguno) {
                    encolar(rechazo(m.session_id, KR_REJECT_BUSY));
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
                        encolar(rechazo(m.session_id, KR_REJECT_WRONG_PASSWORD));
                        return true;
                    }
                }
                if (!(m.permissions & KR_PERM_VIEW) || m.target_code != ownCode) {
                    encolar(rechazo(m.session_id, KR_REJECT_DECLINED));
                    return true;
                }
                std::memcpy(g->sesion, m.session_id, KR_SESSION_ID_SIZE);
                ++g->vista.generation;
                g->vista.rol = m.access_proof_size ? Rol::Preparando : Rol::Preguntado;
                g->vista.quien = ancho(m.technician_name);
                g->vista.permisos = m.permissions & kSessionPermissions;
                g->flujoPedido = m.features;
                g->vista.features = m.features;  // informar el alcance del control antes de aceptar
                if (!(m.features & KR_FEATURE_FILES)) g->vista.permisos &= ~static_cast<uint32_t>(KR_PERM_FILES);
                avisar();
                return true;
            }
            case KR_FRAME_SESSION_ACCEPT: {
                kr_msg_session_accept m;
                if (kr_msg_decode_session_accept(d, c.size(), &m) != KR_OK) return false;
                Bloqueo b(&g->cs);
                if (g->vista.rol == Rol::Pidiendo && es_mia(m.session_id)) {
                    if (g->requestPending || !(m.granted_permissions & KR_PERM_VIEW) ||
                        (m.granted_permissions & ~kSessionPermissions)) return false;
                    g->vista.rol = Rol::Viendo;
                    g->vista.permisos = m.granted_permissions;
                    g->vista.features = m.features;
                    if (!(m.features & KR_FEATURE_FILES)) g->vista.permisos &= ~static_cast<uint32_t>(KR_PERM_FILES);
                    g->vista.platform = m.platform;
                    g->vista.flujo = (m.features & KR_FEATURE_FLOW) != 0;
                    avisar();
                }
                return true;
            }
            case KR_FRAME_SESSION_REJECT: {
                kr_msg_session_reject m;
                if (kr_msg_decode_session_reject(d, c.size(), &m) != KR_OK) return false;
                Bloqueo b(&g->cs);
                if (g->vista.rol == Rol::Pidiendo && es_mia(m.session_id)) {
                    reset_session();
                    poner_aviso(texto_rechazo(m.reason));
                    avisar();
                }
                return true;
            }
            case KR_FRAME_INPUT: {
                kr_msg_input m{};
                if (kr_msg_decode_input(d, c.size(), &m) != KR_OK) return true;
                Bloqueo lock(&g->cs);
                if (g->vista.rol == Rol::Compartiendo && (g->vista.permisos & KR_PERM_CONTROL) &&
                    es_mia(m.session_id)) {
                    g->privacyLast = GetTickCount();
                    // INPUT puede viajar en el mismo segmento TCP que CLIPBOARD.
                    if (g->clipboardPending || g->writingClipboard) {
                        if (g->deferredInput.size() >= 256) return false;
                        g->deferredInput.push_back(m);
                    } else if (inject(m)) g->injected.record(m);
                }
                return true;
            }
            case KR_FRAME_MONITORS:
            case KR_FRAME_PRIVACY:
            case KR_FRAME_SYSTEM: {
                kr_msg_desktop m{};
                if (kr_msg_decode_desktop(tipo, d, c.size(), &m) != KR_OK) return false;
                Bloqueo lock(&g->cs);
                receive_desktop(tipo, m);
                return true;
            }
            case KR_FRAME_CHAT: {
                kr_msg_chat m{};
                if (kr_msg_decode_chat(d, c.size(), &m) != KR_OK) return false;
                Bloqueo lock(&g->cs);
                if (!chat_allowed(g->vista) || !es_mia(m.session_id)) return true;
                if (g->chat.size() >= 64) return false;
                const std::string text(reinterpret_cast<const char*>(m.text), m.size);
                g->chat.push_back(ancho(text.c_str()));
                if (g->chat.size() == 1) PostMessageW(g->ventana, g->mensaje, 4, 0);
                return true;
            }
            case KR_FRAME_FILE: {
                kr_msg_file m{};
                if (kr_msg_decode_file(d, c.size(), &m) != KR_OK) return false;
                Bloqueo lock(&g->cs);
                if (!files_allowed(g->vista) || !es_mia(m.session_id)) return true;
                if (g->incoming.size() >= 8) return false;
                g->incoming.push_back(c);
                SetEvent(g->fileEvent);
                return true;
            }
            case KR_FRAME_CLIPBOARD: {
                kr_msg_clipboard m{};
                if (kr_msg_decode_clipboard(d, c.size(), &m) != KR_OK) return true;
                Bloqueo lock(&g->cs);
                if (clipboard_allowed(g->vista) && es_mia(m.session_id)) {
                    if (m.size) g->clipboard.assign(reinterpret_cast<const char*>(m.text), m.size);
                    else g->clipboard.clear();
                    if (!g->clipboardPending) g->clipboardPending = PostMessageW(g->ventana, g->mensaje, 2, 0) != 0;
                }
                return true;
            }
            case KR_FRAME_VIDEO_ACK: {
                kr_msg_video_ack m;
                if (kr_msg_decode_video_ack(d, c.size(), &m) != KR_OK) return false;
                Bloqueo b(&g->cs);
                if (g->vista.rol == Rol::Compartiendo && g->vista.flujo && es_mia(m.session_id) &&
                    (!g->hayAcuse || m.sequence > g->acuse)) {
                    g->privacyLast = GetTickCount();
                    g->acuse = m.sequence;
                    g->hayAcuse = true;
                    g->acuseTick = g->acuseLlegada = GetTickCount();
                }
                return true;
            }
            case KR_FRAME_CURSOR: {
                kr_msg_cursor m;
                if (kr_msg_decode_cursor(d, c.size(), &m) != KR_OK) return false;
                Bloqueo b(&g->cs);
                if (g->vista.rol == Rol::Viendo && g->vista.flujo && es_mia(m.session_id)) {
                    g->cursor = m;
                    g->hayCursor = true;
                    if (!g->cursorPending) g->cursorPending = PostMessageW(g->ventana, g->mensaje, 3, 0) != 0;
                }
                return true;
            }
            case KR_FRAME_VIDEO: {
                kr_msg_video m;
                if (kr_msg_decode_video(d, c.size(), &m) != KR_OK) return false;
                bool mostrar;
                {
                    Bloqueo b(&g->cs);
                    mostrar = g->vista.rol == Rol::Viendo && es_mia(m.session_id);
                }
                if (mostrar) fotograma(m);
                return true;
            }
            case KR_FRAME_CLOSE: {
                kr_msg_close m;
                if (kr_msg_decode_close(d, c.size(), &m) != KR_OK) return false;
                Bloqueo b(&g->cs);
                const Rol r = g->vista.rol;
                if (r != Rol::Ninguno && es_mia(m.session_id)) {
                    reset_session();
                    if (r == Rol::Preguntado) poner_aviso(L"La solicitud de asistencia se canceló.");
                    else if (m.reason == KR_CLOSE_ERROR) poner_aviso(L"Se cortó la conexión con el otro equipo.");
                    else poner_aviso(r == Rol::Compartiendo ? L"El técnico terminó la sesión."
                                                            : L"El otro equipo terminó la sesión.");
                    avisar();
                }
                return true;
            }
            default:
                return false;
        }
    }

    void cerrar_decodificador_si_no_ve() {
        bool viendo;
        {
            Bloqueo b(&g->cs);
            viendo = g->vista.rol == Rol::Viendo;
        }
        if (!viendo && dec != nullptr) {
            kr_decoder_close(dec);
            dec = nullptr;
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
        std::memcpy(h.device_token, id.token, KR_DEVICE_TOKEN_SIZE);
        std::snprintf(h.client_version, sizeof h.client_version, "%s", kr_version());
        Bloqueo b(&g->cs);
        g->cola.clear();
        g->videos = 0;
        g->cola.push_front(Salida{mensaje(KR_FRAME_HELLO, h, kr_msg_encode_hello), false});
        SecureZeroMemory(h.device_token, sizeof h.device_token);
    }

    LectorTramas lector;
    std::vector<uint8_t> enviando;
    bool enviando_video = false;
    size_t enviado = 0;
    const DWORD inicio = GetTickCount();
    DWORD ultimo_rx = inicio, ultimo_ping = inicio;
    std::vector<uint8_t> buf(65536);
    while (ok && WaitForSingleObject(g->parar, 0) == WAIT_TIMEOUT) {
        prepare_request();
        // Escribir todo lo posible.
        for (;;) {
            if (enviado >= enviando.size()) {
                Bloqueo b(&g->cs);
                if (enviando_video) --g->videos;
                enviando_video = false;
                if (!enviando.empty() && (enviando[3] == KR_FRAME_SESSION_REQUEST || enviando[3] == KR_FRAME_HELLO))
                    SecureZeroMemory(enviando.data(), enviando.size());
                enviando.clear();
                enviado = 0;
                if (g->cola.empty()) break;
                enviando = std::move(g->cola.front().datos);
                enviando_video = g->cola.front().video;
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
        proc.cerrar_decodificador_si_no_ve();

        const DWORD ahora = GetTickCount();
        if (!proc.bienvenido && ahora - inicio > kEsperaWelcomeMs) ok = false;  // token rechazado
        if (proc.bienvenido && ahora - ultimo_ping >= proc.ping * 1000) {
            Bloqueo b(&g->cs);
            encolar(armar_trama(KR_FRAME_PING, nullptr, 0));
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
    InitializeCriticalSection(&g->cs_foto);
    g->config = config;
    g->ventana = ventana;
    g->mensaje = mensaje_aviso;
    g->parar = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g->hay_salida = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g->fileEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g->privacyStop = CreateEventW(nullptr, TRUE, TRUE, nullptr);
    if (!g->parar || !g->hay_salida || !g->fileEvent || !g->privacyStop) return false;
    g->fileThread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, file_worker, nullptr, 0, nullptr));
    if (!g->fileThread) return false;
    g->hilo = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, hilo_relay, nullptr, 0, nullptr));
    return g->hilo != nullptr;
}

void detener_sesiones(DWORD espera_ms) {
    if (g == nullptr) return;
    terminar_sesion();  // avisa al otro extremo si la conexión sigue viva
    if (g->hilo != nullptr) WaitForSingleObject(g->hilo, 300);  // deja salir el CLOSE
    SetEvent(g->parar);
    g->cancelador.cancelar();
    InterlockedExchange(&g->capturando, 0);
    if (g->hilo != nullptr && WaitForSingleObject(g->hilo, espera_ms) != WAIT_OBJECT_0) return;
    esperar_captura();
    if (g->fileThread && WaitForSingleObject(g->fileThread, espera_ms) != WAIT_OBJECT_0) return;
    if (g->fileThread) CloseHandle(g->fileThread);
    if (g->hilo) CloseHandle(g->hilo);
    CloseHandle(g->privacyStop);
    CloseHandle(g->fileEvent);
    CloseHandle(g->parar);
    CloseHandle(g->hay_salida);
    DeleteCriticalSection(&g->cs_foto);
    DeleteCriticalSection(&g->cs);
    delete g;
    g = nullptr;
}

EstadoSesion leer_sesion() {
    if (g == nullptr) return EstadoSesion();
    Bloqueo b(&g->cs);
    return g->vista;
}

bool pedir_sesion(uint32_t codigo, const char* password, size_t size) {
    if (!g || size > sizeof g->password || (size && !password) || codigo < 100000000 || codigo > 999999999) return false;
    Bloqueo lock(&g->cs);
    if (g->vista.relay != EstadoRelay::Conectado || g->vista.rol != Rol::Ninguno) return false;
    if (kr_random_bytes(g->sesion, KR_SESSION_ID_SIZE) != KR_OK) return false;
    {
        Bloqueo f(&g->cs_foto);
        g->latest = {};
        InterlockedExchange(&g->foto_avisada, 0);
    }
    ++g->vista.generation;
    g->vista.rol = Rol::Pidiendo;
    g->vista.otro = codigo;
    g->vista.permisos = kSessionPermissions;
    if (size) std::memcpy(g->password, password, size);
    g->passwordSize = size;
    g->requestPending = true;
    SetEvent(g->hay_salida);
    avisar();
    return true;
}

void responder_solicitud(uint32_t permissions, uint32_t generation) {
    if (!g) return;
    Bloqueo lock(&g->cs);
    if (g->vista.rol != Rol::Preguntado || generation != g->vista.generation) return;
    g->vista.permisos &= permissions;
    if (g->vista.permisos & KR_PERM_VIEW) g->vista.rol = Rol::Preparando;
    else {
        encolar(rechazo(g->sesion, KR_REJECT_DECLINED));
        reset_session();
    }
    avisar();
}

void start_sharing(uint32_t generation) {
    esperar_captura();
    {
        Bloqueo lock(&g->cs);
        if (g->vista.rol != Rol::Preparando || generation != g->vista.generation) return;
        kr_msg_session_accept m{};
        std::memcpy(m.session_id, g->sesion, KR_SESSION_ID_SIZE);
        m.granted_permissions = g->vista.permisos;
        m.platform = KR_PLATFORM_WINDOWS;
        m.features = g->flujoPedido;  // esta versión entiende todo lo que conoce el motor
        g->vista.flujo = (m.features & KR_FEATURE_FLOW) != 0;
        g->vista.features = m.features;
        g->hayAcuse = false;
        encolar(mensaje(KR_FRAME_SESSION_ACCEPT, m, kr_msg_encode_session_accept));
        g->vista.rol = Rol::Compartiendo;
        refresh_screens();
        InterlockedExchange(&g->capturando, 1);
        avisar();
    }
    iniciar_captura();
}

bool send_input(kr_msg_input event, uint32_t generation) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    if (g->vista.rol != Rol::Viendo || g->vista.generation != generation ||
        !(g->vista.permisos & KR_PERM_CONTROL)) return false;
    if (g->cola.size() >= 512) {
        terminar_sesion();  // una red detenida no debe acumular acciones para ejecutarlas más tarde
        return false;
    }
    std::memcpy(event.session_id, g->sesion, sizeof event.session_id);
    auto frame = mensaje(KR_FRAME_INPUT, event, kr_msg_encode_input);
    if (frame.empty()) return false;
    encolar(std::move(frame));
    return true;
}

void send_clipboard(const std::string& text, uint32_t generation) {
    if (!g || text.size() > KR_MAX_CLIPBOARD_TEXT) return;
    Bloqueo lock(&g->cs);
    if (!clipboard_allowed(g->vista) || g->vista.generation != generation) return;
    kr_msg_clipboard m{};
    std::memcpy(m.session_id, g->sesion, sizeof m.session_id);
    m.text = reinterpret_cast<const uint8_t*>(text.data());
    m.size = text.size();
    std::vector<uint8_t> bytes(text.size() + 32);
    size_t n = 0;
    if (kr_msg_encode_clipboard(&m, bytes.data(), bytes.size(), &n) != KR_OK) return;
    if (!g->cola.empty() && g->cola.back().datos[3] == KR_FRAME_CLIPBOARD) g->cola.pop_back();
    if (g->cola.size() >= 512) { terminar_sesion(); return; }
    encolar(armar_trama(KR_FRAME_CLIPBOARD, bytes.data(), n));
}

bool take_clipboard(std::string& text, uint32_t generation) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    if (!clipboard_allowed(g->vista) || g->vista.generation != generation || !g->clipboardPending) return false;
    text.swap(g->clipboard);
    g->clipboard.clear();
    g->clipboardPending = false;
    g->writingClipboard = true;
    return true;
}

void terminar_sesion() {
    if (g == nullptr) return;
    {
        Bloqueo b(&g->cs);
        switch (g->vista.rol) {
            case Rol::Ninguno: return;
            case Rol::Pidiendo:
                if (!g->requestPending) encolar(cierre(g->sesion, KR_CLOSE_USER));
                break;
            case Rol::Preparando:
            case Rol::Preguntado: encolar(rechazo(g->sesion, KR_REJECT_DECLINED)); break;
            default: encolar(cierre(g->sesion, KR_CLOSE_USER)); break;
        }
        reset_session();
        avisar();
    }
}

void finish_clipboard(uint32_t generation, bool success) {
    if (!g) return;
    Bloqueo lock(&g->cs);
    if (generation != g->vista.generation || !g->writingClipboard) return;
    g->writingClipboard = false;
    if (g->clipboardPending) return;
    if (success && g->vista.rol == Rol::Compartiendo && (g->vista.permisos & KR_PERM_CONTROL)) {
        for (const auto& m : g->deferredInput) if (inject(m)) g->injected.record(m);
    } else if (!g->deferredInput.empty()) g->injected.release(inject);
    g->deferredInput.clear();
}

bool update_session_options(SessionOptions options) {
    if (!g || (options.fps != 15 && options.fps != 20 && options.fps != 30 && options.fps != 60) ||
        options.kbps < 500 || options.kbps > 16000) return false;
    Bloqueo lock(&g->cs);
    const bool changed = g->config.options.privacyMode != options.privacyMode;
    g->config.options = options;
    if (changed && g->vista.rol == Rol::Compartiendo && desktop_allowed(g->vista, KR_FRAME_PRIVACY)) {
        SetEvent(g->privacyStop);
        desktop_result(KR_FRAME_PRIVACY, options.privacyMode ? KR_PRIVACY_OFF : KR_PRIVACY_DENIED);
    }
    if (!options.accept && (g->vista.rol == Rol::Preguntado || g->vista.rol == Rol::Preparando)) {
        encolar(rechazo(g->sesion, KR_REJECT_BLOCKED));
        reset_session();
        avisar();
    }
    return true;
}

void video_shown(uint64_t sequence, uint32_t generation) {
    if (!g) return;
    Bloqueo lock(&g->cs);
    if (g->vista.rol != Rol::Viendo || !g->vista.flujo || generation != g->vista.generation) return;
    kr_msg_video_ack m{};
    std::memcpy(m.session_id, g->sesion, KR_SESSION_ID_SIZE);
    m.sequence = sequence;
    encolar(mensaje(KR_FRAME_VIDEO_ACK, m, kr_msg_encode_video_ack));
}

bool remote_cursor(kr_msg_cursor& cursor, uint32_t generation) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    g->cursorPending = false;
    if (g->vista.rol != Rol::Viendo || !g->hayCursor || generation != g->vista.generation) return false;
    cursor = g->cursor;
    return true;
}

void latest_frame(ViewerFrame& visible, uint32_t generation) {
    if (!g) return;
    Bloqueo lock(&g->cs);
    if (g->vista.rol != Rol::Viendo || generation != g->vista.generation) { visible = {}; return; }
    Bloqueo frame(&g->cs_foto);
    if (InterlockedExchange(&g->foto_avisada, 0)) std::swap(visible, g->latest);
}

bool take_finished(SessionId& id) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    if (g->finished.empty()) return false;
    id = g->finished.front();
    g->finished.pop_front();
    return true;
}

bool send_chat(const std::string& text, uint32_t generation) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    if (generation != g->vista.generation || !chat_allowed(g->vista) || g->cola.size() >= 512) return false;
    kr_msg_chat m{};
    std::memcpy(m.session_id, g->sesion, sizeof m.session_id);
    m.text = reinterpret_cast<const uint8_t*>(text.data());
    m.size = text.size();
    uint8_t buf[KR_MAX_CHAT_PAYLOAD];
    size_t n = 0;
    if (kr_msg_encode_chat(&m, buf, sizeof buf, &n) != KR_OK) return false;
    encolar(armar_trama(KR_FRAME_CHAT, buf, n));
    return true;
}

bool take_chat(std::wstring& text, uint32_t generation) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    if (generation != g->vista.generation || !chat_allowed(g->vista) || g->chat.empty()) return false;
    text.swap(g->chat.front());
    g->chat.pop_front();
    return true;
}

bool send_files(std::vector<std::wstring> paths, uint32_t generation) {
    if (!g || paths.empty() || paths.size() > transfer::maxEntries) return false;
    Bloqueo lock(&g->cs);
    if (generation != g->vista.generation || !files_allowed(g->vista) || g->progress[1].id) return false;
    g->paths = std::move(paths);
    g->progress[1] = {L"", L"Preparando envío", 0, 0, UINT32_MAX, GetTickCount64()};
    progress_changed();
    SetEvent(g->fileEvent);
    return true;
}

void cancel_file(bool sending, uint32_t id, uint32_t generation) {
    if (!g || !id) return;
    Bloqueo lock(&g->cs);
    if (generation != g->vista.generation || !files_allowed(g->vista) || g->progress[sending].id != id) return;
    g->cancel[sending] = id;
    SetEvent(g->fileEvent);
}

bool file_progress(transfer::Progress& sending, transfer::Progress& receiving, uint32_t generation) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    if (generation != g->vista.generation || !files_allowed(g->vista)) return false;
    sending = g->progress[1];
    receiving = g->progress[0];
    g->progressPending = false;
    return true;
}

void displays_changed() {
    if (!g) return;
    Bloqueo lock(&g->cs);
    if (g->vista.rol != Rol::Compartiendo) return;
    SetEvent(g->privacyStop);
    g->injected.release(inject);
    g->deferredInput.clear();
    refresh_screens();
}

bool send_desktop(uint32_t generation, uint32_t op, uint32_t index, uint32_t revision) {
    if (!g) return false;
    Bloqueo lock(&g->cs);
    const auto& state = g->vista;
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
    return queue_desktop(type, m);
}
