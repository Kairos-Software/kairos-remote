// Conexión con el panel: Winsock (Vista+) con tiempos límite y el TLS 1.3 del motor.
// No se usa WinHTTP porque en Windows Vista no negocia TLS 1.2 ni 1.3.
#include "conexion.h"

#include <ws2tcpip.h>
#include <windows.h>

#include <climits>
#include <cstring>
#include <vector>

namespace {

constexpr DWORD kConnectTimeoutMs = 10000;
constexpr DWORD kIoTimeoutMs = 15000;

std::string to_utf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

bool host_chars_ok(const std::string& h, bool ipv6) {
    if (h.empty() || h.size() > 253) return false;
    for (const char c : h) {
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
                        c == '-' || (ipv6 && c == ':');
        if (!ok) return false;
    }
    return true;
}

SOCKET connect_with_timeout(const PanelUrl& url, Cancelador* cancelador, int* error) {  // ver conectar_socket
    addrinfo hints = {};
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    hints.ai_protocol = IPPROTO_TCP;
    char port[8];
    wsprintfA(port, "%u", static_cast<unsigned>(url.port));
    addrinfo* list = nullptr;
    if (getaddrinfo(url.host.c_str(), port, &hints, &list) != 0 || list == nullptr) {
        *error = WSAGetLastError();
        return INVALID_SOCKET;
    }
    SOCKET result = INVALID_SOCKET;
    for (addrinfo* a = list; a != nullptr && result == INVALID_SOCKET; a = a->ai_next) {
        SOCKET s = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
        if (s == INVALID_SOCKET) {
            *error = WSAGetLastError();
            continue;
        }
        cancelador->activar(s);
        u_long nonblocking = 1;
        ioctlsocket(s, FIONBIO, &nonblocking);
        bool ok = connect(s, a->ai_addr, static_cast<int>(a->ai_addrlen)) == 0;
        if (!ok && WSAGetLastError() == WSAEWOULDBLOCK) {
            fd_set wr, ex;
            FD_ZERO(&wr);
            FD_ZERO(&ex);
            FD_SET(s, &wr);
            FD_SET(s, &ex);
            timeval tv = {static_cast<long>(kConnectTimeoutMs / 1000), 0};
            if (select(0, nullptr, &wr, &ex, &tv) > 0) {
                // Conectado si quedó en "escritura"; si quedó en "excepción", SO_ERROR dice por qué
                // (por ejemplo 10061, conexión rechazada).
                int so_error = 0;
                int len = sizeof so_error;
                const bool leido =
                    getsockopt(s, SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&so_error), &len) == 0;
                ok = leido && so_error == 0 && FD_ISSET(s, &wr);
                if (!ok) *error = leido && so_error != 0 ? so_error : WSAECONNREFUSED;
            } else {
                *error = WSAETIMEDOUT;
            }
        } else if (!ok) {
            *error = WSAGetLastError();
        }
        if (ok) {
            nonblocking = 0;
            ioctlsocket(s, FIONBIO, &nonblocking);
            const DWORD t = kIoTimeoutMs;
            setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&t), sizeof t);
            setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&t), sizeof t);
            BOOL nodelay = TRUE;
            setsockopt(s, IPPROTO_TCP, TCP_NODELAY, reinterpret_cast<const char*>(&nodelay), sizeof nodelay);
            result = s;
        } else {
            cancelador->desactivar();
            closesocket(s);
        }
    }
    freeaddrinfo(list);
    return result;
}

// Transporte del TLS del motor sobre un socket bloqueante con tiempos límite.
int tls_send(void* user, const uint8_t* data, size_t len) {
    const SOCKET s = *static_cast<SOCKET*>(user);
    const int n = send(s, reinterpret_cast<const char*>(data), len > INT_MAX ? INT_MAX : static_cast<int>(len), 0);
    return n > 0 ? n : -1;
}
int tls_recv(void* user, uint8_t* data, size_t len) {
    const SOCKET s = *static_cast<SOCKET*>(user);
    const int n = recv(s, reinterpret_cast<char*>(data), len > INT_MAX ? INT_MAX : static_cast<int>(len), 0);
    return n > 0 ? n : -1;  // 0 = cierre del otro extremo: para TLS es un error de transporte
}

}  // namespace

Cancelador::Cancelador() { InitializeCriticalSection(&cs_); }
Cancelador::~Cancelador() { DeleteCriticalSection(&cs_); }
void Cancelador::activar(SOCKET s) {
    EnterCriticalSection(&cs_);
    activo_ = s;
    if (cancelado_) shutdown(s, SD_BOTH);
    LeaveCriticalSection(&cs_);
}
void Cancelador::desactivar() {
    EnterCriticalSection(&cs_);
    activo_ = INVALID_SOCKET;
    LeaveCriticalSection(&cs_);
}
void Cancelador::cancelar() {
    EnterCriticalSection(&cs_);
    cancelado_ = true;
    if (activo_ != INVALID_SOCKET) shutdown(activo_, SD_BOTH);  // no libera el socket: lo cierra su dueño
    LeaveCriticalSection(&cs_);
}

bool parse_panel_url(const std::wstring& wurl, PanelUrl* out, std::wstring* error) {
    *out = PanelUrl();
    std::string url = to_utf8(wurl);
    std::string rest;
    if (url.compare(0, 8, "https://") == 0) {
        out->https = true;
        out->port = 443;
        rest = url.substr(8);
    } else if (url.compare(0, 7, "http://") == 0) {
        out->https = false;
        out->port = 80;
        rest = url.substr(7);
    } else {
        *error = L"La dirección del panel debe empezar con https://";
        return false;
    }
    if (!rest.empty() && rest.back() == '/') rest.pop_back();
    if (rest.find('/') != std::string::npos || rest.find('@') != std::string::npos || rest.empty()) {
        *error = L"La dirección del panel solo puede tener nombre y puerto.";
        return false;
    }
    std::string port_text;
    bool ipv6 = false;
    if (rest[0] == '[') {
        const size_t close = rest.find(']');
        if (close == std::string::npos) {
            *error = L"Dirección IPv6 mal escrita.";
            return false;
        }
        out->host = rest.substr(1, close - 1);
        ipv6 = true;
        if (close + 1 < rest.size()) {
            if (rest[close + 1] != ':') {
                *error = L"Dirección IPv6 mal escrita.";
                return false;
            }
            port_text = rest.substr(close + 2);
        }
    } else {
        const size_t colon = rest.find(':');
        out->host = rest.substr(0, colon);
        if (colon != std::string::npos) port_text = rest.substr(colon + 1);
    }
    if (!host_chars_ok(out->host, ipv6)) {
        *error = L"Nombre del panel inválido.";
        return false;
    }
    if (!port_text.empty()) {
        if (port_text.size() > 5) {
            *error = L"Puerto inválido.";
            return false;
        }
        unsigned long p = 0;
        for (const char c : port_text) {
            if (c < '0' || c > '9') {
                *error = L"Puerto inválido.";
                return false;
            }
            p = p * 10 + static_cast<unsigned long>(c - '0');
        }
        if (p == 0 || p > 65535) {
            *error = L"Puerto inválido.";
            return false;
        }
        out->port = static_cast<unsigned short>(p);
    }
    for (auto& c : out->host) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    out->loopback = out->host == "127.0.0.1" || out->host == "::1" || out->host == "localhost";
    if (!out->https && !out->loopback) {
        *error = L"Sin cifrar (http://) solo se permite hacia este mismo equipo, para pruebas.";
        return false;
    }
    out->host_header = ipv6 ? "[" + out->host + "]" : out->host;
    const bool default_port = (out->https && out->port == 443) || (!out->https && out->port == 80);
    if (!default_port) {
        char p[8];
        wsprintfA(p, ":%u", static_cast<unsigned>(out->port));
        out->host_header += p;
    }
    return true;
}

SOCKET conectar_socket(const PanelUrl& url, Cancelador* cancelador, int* error) {
    return connect_with_timeout(url, cancelador, error);
}

bool parse_relay_url(const std::wstring& texto, PanelUrl* out, std::wstring* error) {
    std::wstring panel;
    if (texto.compare(0, 6, L"tls://") == 0) {
        panel = L"https://" + texto.substr(6);
    } else if (texto.compare(0, 6, L"tcp://") == 0) {
        panel = L"http://" + texto.substr(6);
    } else {
        *error = L"La dirección del servicio de sesiones debe empezar con tls://";
        return false;
    }
    // El puerto es obligatorio: el relay no usa el 443 ni el 80.
    const size_t fin_host = texto.find(L']');
    if (texto.find(L':', fin_host == std::wstring::npos ? 6 : fin_host) == std::wstring::npos) {
        *error = L"Indicá el puerto del servicio de sesiones, por ejemplo tls://servidor:8443";
        return false;
    }
    std::wstring e;
    if (!parse_panel_url(panel, out, &e)) {
        *error = L"Dirección del servicio de sesiones inválida: " + e;
        return false;
    }
    return true;
}

PanelUrl relay_del_panel(const PanelUrl& panel) {
    PanelUrl r = panel;
    r.port = kPuertoRelay;
    const bool ipv6 = r.host.find(':') != std::string::npos;
    char p[8];
    wsprintfA(p, ":%u", static_cast<unsigned>(kPuertoRelay));
    r.host_header = (ipv6 ? "[" + r.host + "]" : r.host) + p;
    return r;
}

Intercambio panel_exchange(const PanelUrl& url, const char* ca_pem, const char* request, size_t len,
                           Cancelador* cancelador) {
    Intercambio r;
    SOCKET s = connect_with_timeout(url, cancelador, &r.error_sistema);
    if (s == INVALID_SOCKET) return r;  // SinRed

    kr_tls* tls = nullptr;
    bool ok = true;
    if (url.https) {
        r.detalle = kr_tls_client_new_ca(url.host.c_str(), ca_pem, tls_send, tls_recv, &s, &tls);
        if (r.detalle == KR_OK) {
            r.detalle = KR_WANT_IO;
            for (int i = 0; i < 64 && r.detalle == KR_WANT_IO; ++i) r.detalle = kr_tls_handshake(tls);
        }
        if (r.detalle != KR_OK) {
            ok = false;
            r.resultado = r.detalle == KR_ERR_IO ? Resultado::SinRed : Resultado::Seguridad;
            r.error_sistema = WSAGetLastError();
        }
    }

    // Envío completo de la petición.
    size_t sent = 0;
    while (ok && sent < len) {
        size_t n = 0;
        if (tls != nullptr) {
            r.detalle = kr_tls_write(tls, reinterpret_cast<const uint8_t*>(request) + sent, len - sent, &n);
            if (r.detalle == KR_WANT_IO) continue;
            if (r.detalle != KR_OK) ok = false;
        } else {
            const size_t chunk = len - sent > INT_MAX ? INT_MAX : len - sent;
            const int w = send(s, request + sent, static_cast<int>(chunk), 0);
            if (w <= 0) {
                ok = false;
            } else {
                n = static_cast<size_t>(w);
            }
        }
        if (!ok) r.error_sistema = WSAGetLastError();
        sent += n;
    }

    // Lectura hasta tener una respuesta completa o el cierre.
    if (ok) {
        std::vector<uint8_t> buf;
        buf.reserve(4096);
        uint8_t chunk[4096];
        for (;;) {
            size_t n = 0;
            bool closed = false;
            if (tls != nullptr) {
                const kr_status st = kr_tls_read(tls, chunk, sizeof chunk, &n);
                if (st == KR_WANT_IO) continue;
                if (st != KR_OK) closed = true;  // cierre ordenado o del transporte
            } else {
                const int got = recv(s, reinterpret_cast<char*>(chunk), static_cast<int>(sizeof chunk), 0);
                if (got <= 0) {
                    closed = true;
                } else {
                    n = static_cast<size_t>(got);
                }
            }
            if (buf.size() + n > KR_PANEL_MAX_RESPONSE) {
                r.resultado = Resultado::Formato;
                r.detalle = KR_ERR_FORMAT;
                break;
            }
            buf.insert(buf.end(), chunk, chunk + n);
            const kr_status st = kr_panel_parse_response(buf.empty() ? nullptr : buf.data(), buf.size(),
                                                         closed ? 1 : 0, &r.reply);
            if (st == KR_OK) {
                r.resultado = Resultado::Ok;
                r.detalle = KR_OK;
                break;
            }
            if (st != KR_NEED_MORE) {
                // Sin ningún byte es un corte de red; con bytes inválidos, un error del servidor.
                r.resultado = buf.empty() ? Resultado::SinRed : Resultado::Formato;
                r.detalle = st;
                r.error_sistema = WSAGetLastError();
                break;
            }
        }
        SecureZeroMemory(chunk, sizeof chunk);
    }

    kr_tls_free(tls);
    cancelador->desactivar();
    closesocket(s);
    return r;
}
