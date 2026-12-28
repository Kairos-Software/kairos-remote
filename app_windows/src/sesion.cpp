// Sesiones remotas con el relay (relay/servidor.py, protocolo en motor/PROTOCOLO.md).
//
// Hilo de red: espera el alta en el panel, se conecta al relay (TLS 1.3 del motor sobre un
// socket no bloqueante), se presenta con HELLO y mantiene la conexión con PING. Lee y escribe
// tramas sin bloquearse: la interfaz y el hilo de captura solo encolan lo que hay que enviar.
//
// Técnico: pedir_sesion -> SESSION_REQUEST -> SESSION_ACCEPT / SESSION_REJECT -> VIDEO (se
// decodifica acá y queda listo para el visor) -> CLOSE.
// Equipo asistido: SESSION_REQUEST -> la interfaz pregunta -> SESSION_ACCEPT inicia el hilo de
// captura (GDI + VP8, 10 cuadros por segundo) -> CLOSE lo detiene.
// Nada de la pantalla sale del equipo antes de que la persona acepte.
#include "sesion.h"

#include "identidad.h"
#include "tramas.h"
#include "trabajador.h"

#include <process.h>

#include <cstdio>
#include <deque>

namespace {

constexpr DWORD kEsperaWelcomeMs = 15000;
constexpr uint32_t kFps = 10;
constexpr uint32_t kKbps = 2500;
constexpr int kMaxVideosEnCola = 3;
constexpr DWORD kClaveCadaMs = 3000;  // fotograma clave periódico: el relay puede descartar video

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

    CRITICAL_SECTION cs_foto;
    std::vector<uint8_t> foto;
    uint32_t foto_ancho = 0, foto_alto = 0;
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
    g->cola.push_back(Salida{std::move(datos), video});
    if (video) ++g->videos;
    SetEvent(g->hay_salida);
}

template <typename M, typename F>
std::vector<uint8_t> mensaje(uint8_t tipo, const M& m, F codificar) {
    uint8_t buf[256];
    size_t n = 0;
    if (codificar(&m, buf, sizeof buf, &n) != KR_OK) return {};
    return armar_trama(tipo, buf, n);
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
        case KR_REJECT_OFFLINE: return L"El equipo no está conectado o el ID no existe.";
        default: return L"No se pudo iniciar la sesión.";
    }
}

// ---- Captura (equipo asistido) ------------------------------------------------------------

void fin_por_error_local(const wchar_t* texto) {
    Bloqueo b(&g->cs);
    if (g->vista.rol != Rol::Compartiendo) return;
    encolar(cierre(g->sesion, KR_CLOSE_ERROR));
    g->vista.rol = Rol::Ninguno;
    poner_aviso(texto);
    InterlockedExchange(&g->capturando, 0);
    avisar();
}

unsigned __stdcall hilo_captura(void*) {
    uint8_t sesion[KR_SESSION_ID_SIZE];
    {
        Bloqueo b(&g->cs);
        std::memcpy(sesion, g->sesion, sizeof sesion);
    }
    kr_capturer* cap = nullptr;
    if (kr_capturer_open(&cap) != KR_OK) {
        fin_por_error_local(L"No se pudo capturar la pantalla de este equipo.");
        return 0;
    }
    kr_encoder* enc = nullptr;
    uint32_t w = 0, h = 0;
    uint64_t secuencia = 0;
    DWORD ultima_clave = 0;
    bool forzar = true;
    while (InterlockedCompareExchange(&g->capturando, 1, 1) == 1 && WaitForSingleObject(g->parar, 0) == WAIT_TIMEOUT) {
        const DWORD t0 = GetTickCount();
        kr_image img;
        if (kr_capturer_frame(cap, &img) == KR_OK) {
            if (enc == nullptr || img.width != w || img.height != h) {
                kr_encoder_close(enc);
                enc = nullptr;
                w = img.width;
                h = img.height;
                if (kr_encoder_open(w, h, kFps, kKbps, &enc) != KR_OK) {
                    fin_por_error_local(L"No se pudo preparar el video de la pantalla.");
                    break;
                }
                forzar = true;
            }
            bool lugar;
            {
                Bloqueo b(&g->cs);
                lugar = g->videos < kMaxVideosEnCola;
            }
            // Sin lugar en la cola (red lenta) se saltea el cuadro sin codificarlo.
            if (lugar) {
                kr_packet pk;
                if (kr_encoder_encode(enc, &img, forzar || t0 - ultima_clave > kClaveCadaMs ? 1 : 0, &pk) == KR_OK &&
                    pk.size > 0) {
                    forzar = false;
                    if (pk.keyframe) ultima_clave = t0;
                    kr_msg_video m{};
                    std::memcpy(m.session_id, sesion, sizeof sesion);
                    m.sequence = secuencia++;
                    m.width = w;
                    m.height = h;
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
                        Bloqueo b(&g->cs);
                        if (g->vista.rol == Rol::Compartiendo) encolar(std::move(t), true);
                    }
                }
            }
        }
        const DWORD usado = GetTickCount() - t0;
        if (usado < 1000 / kFps) WaitForSingleObject(g->parar, 1000 / kFps - usado);
    }
    kr_encoder_close(enc);
    kr_capturer_close(cap);
    return 0;
}

void esperar_captura() {
    if (g->captura != nullptr) {
        WaitForSingleObject(g->captura, 5000);
        CloseHandle(g->captura);
        g->captura = nullptr;
    }
}

// Solo desde el hilo de la interfaz (o al terminar): espera al hilo anterior antes de crear otro.
void iniciar_captura() {
    esperar_captura();
    InterlockedExchange(&g->capturando, 1);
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
        g->vista.rol = Rol::Ninguno;
        InterlockedExchange(&g->capturando, 0);
        poner_aviso(habia_sesion ? L"Se cortó la conexión: la sesión terminó." : L"Se cortó la conexión con el servicio.");
        avisar();
    }
}

struct Procesador {
    bool bienvenido = false;
    uint32_t ping = 20;
    kr_decoder* dec = nullptr;

    ~Procesador() { kr_decoder_close(dec); }

    bool es_mia(const uint8_t* sesion) const { return std::memcmp(sesion, g->sesion, KR_SESSION_ID_SIZE) == 0; }

    void fotograma(const kr_msg_video& m) {
        if (dec == nullptr && (!m.keyframe || kr_decoder_open(&dec) != KR_OK)) return;
        kr_image img;
        if (kr_decoder_decode(dec, m.data, m.size, &img) != KR_OK || img.width == 0 || img.height == 0) return;
        {
            Bloqueo b(&g->cs_foto);
            g->foto.resize(static_cast<size_t>(img.width) * img.height * 4);
            for (uint32_t y = 0; y < img.height; ++y) {
                std::memcpy(&g->foto[static_cast<size_t>(y) * img.width * 4], img.pixels + static_cast<size_t>(y) * img.stride,
                            static_cast<size_t>(img.width) * 4);
            }
            g->foto_ancho = img.width;
            g->foto_alto = img.height;
        }
        if (InterlockedExchange(&g->foto_avisada, 1) == 0) PostMessageW(g->ventana, g->mensaje, 1, 0);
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
                publicar_relay(EstadoRelay::Conectado);
                return true;
            }
            case KR_FRAME_PING:
                return c.empty();
            case KR_FRAME_SESSION_REQUEST: {
                kr_msg_session_request m;
                if (!bienvenido || kr_msg_decode_session_request(d, c.size(), &m) != KR_OK) return false;
                Bloqueo b(&g->cs);
                if (g->vista.rol != Rol::Ninguno) {
                    encolar(rechazo(m.session_id, KR_REJECT_BUSY));
                    return true;
                }
                std::memcpy(g->sesion, m.session_id, KR_SESSION_ID_SIZE);
                g->vista.rol = Rol::Preguntado;
                g->vista.quien = ancho(m.technician_name);
                g->vista.permisos = m.permissions;
                avisar();
                return true;
            }
            case KR_FRAME_SESSION_ACCEPT: {
                kr_msg_session_accept m;
                if (kr_msg_decode_session_accept(d, c.size(), &m) != KR_OK) return false;
                Bloqueo b(&g->cs);
                if (g->vista.rol == Rol::Pidiendo && es_mia(m.session_id)) {
                    g->vista.rol = Rol::Viendo;
                    g->vista.permisos = m.granted_permissions;
                    avisar();
                }
                return true;
            }
            case KR_FRAME_SESSION_REJECT: {
                kr_msg_session_reject m;
                if (kr_msg_decode_session_reject(d, c.size(), &m) != KR_OK) return false;
                Bloqueo b(&g->cs);
                if (g->vista.rol == Rol::Pidiendo && es_mia(m.session_id)) {
                    g->vista.rol = Rol::Ninguno;
                    poner_aviso(texto_rechazo(m.reason));
                    avisar();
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
                    g->vista.rol = Rol::Ninguno;
                    InterlockedExchange(&g->capturando, 0);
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
        // Escribir todo lo posible.
        for (;;) {
            if (enviado >= enviando.size()) {
                Bloqueo b(&g->cs);
                if (enviando_video) --g->videos;
                enviando_video = false;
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
            while (ok && lector.siguiente(&tipo, &carga)) ok = proc.procesar(tipo, carga);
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
    if (g != nullptr) return false;
    g = new Compartido();
    InitializeCriticalSection(&g->cs);
    InitializeCriticalSection(&g->cs_foto);
    g->config = config;
    g->ventana = ventana;
    g->mensaje = mensaje_aviso;
    g->parar = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g->hay_salida = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (g->parar == nullptr || g->hay_salida == nullptr) return false;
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
    if (g->hilo != nullptr) CloseHandle(g->hilo);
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

bool pedir_sesion(uint32_t codigo) {
    if (g == nullptr) return false;
    Bloqueo b(&g->cs);
    if (g->vista.relay != EstadoRelay::Conectado || g->vista.rol != Rol::Ninguno) return false;
    kr_msg_session_request m{};
    if (kr_random_bytes(m.session_id, KR_SESSION_ID_SIZE) != KR_OK) return false;
    m.target_code = codigo;
    m.permissions = KR_PERM_VIEW;  // primera etapa: solo ver
    std::vector<uint8_t> t = mensaje(KR_FRAME_SESSION_REQUEST, m, kr_msg_encode_session_request);
    if (t.empty()) return false;
    std::memcpy(g->sesion, m.session_id, KR_SESSION_ID_SIZE);
    {
        Bloqueo f(&g->cs_foto);
        g->foto.clear();
        g->foto_ancho = g->foto_alto = 0;
    }
    g->vista.rol = Rol::Pidiendo;
    g->vista.otro = codigo;
    g->vista.permisos = KR_PERM_VIEW;
    encolar(std::move(t));
    avisar();
    return true;
}

void responder_solicitud(bool aceptar) {
    if (g == nullptr) return;
    bool capturar = false;
    {
        Bloqueo b(&g->cs);
        if (g->vista.rol != Rol::Preguntado) return;
        if (aceptar && (g->vista.permisos & KR_PERM_VIEW)) {
            kr_msg_session_accept m{};
            std::memcpy(m.session_id, g->sesion, KR_SESSION_ID_SIZE);
            m.granted_permissions = KR_PERM_VIEW;  // el control todavía no existe: nunca se concede
            encolar(mensaje(KR_FRAME_SESSION_ACCEPT, m, kr_msg_encode_session_accept));
            g->vista.rol = Rol::Compartiendo;
            g->vista.permisos = KR_PERM_VIEW;
            capturar = true;
        } else {
            encolar(rechazo(g->sesion, KR_REJECT_DECLINED));
            g->vista.rol = Rol::Ninguno;
        }
        avisar();
    }
    if (capturar) iniciar_captura();
}

void terminar_sesion() {
    if (g == nullptr) return;
    {
        Bloqueo b(&g->cs);
        switch (g->vista.rol) {
            case Rol::Ninguno: return;
            case Rol::Preguntado: encolar(rechazo(g->sesion, KR_REJECT_DECLINED)); break;
            default: encolar(cierre(g->sesion, KR_CLOSE_USER)); break;
        }
        g->vista.rol = Rol::Ninguno;
        InterlockedExchange(&g->capturando, 0);
        avisar();
    }
}

void bloquear_fotograma(const std::vector<uint8_t>** bgra, uint32_t* w, uint32_t* h) {
    EnterCriticalSection(&g->cs_foto);
    InterlockedExchange(&g->foto_avisada, 0);
    *bgra = &g->foto;
    *w = g->foto_ancho;
    *h = g->foto_alto;
}

void liberar_fotograma() { LeaveCriticalSection(&g->cs_foto); }
