// Conexión con el panel web: dirección, socket con tiempos límite y TLS del motor.
#pragma once

#include "kairos/kairos.h"

#include <winsock2.h>

#include <string>

struct PanelUrl {
    bool https = true;
    std::string host;         // nombre o IP, sin corchetes ni puerto (DNS y nombre TLS)
    std::string host_header;  // valor de la cabecera Host
    unsigned short port = 443;
    bool loopback = false;    // 127.0.0.1, ::1 o localhost: único caso en que se permite http
};

// Acepta "https://host[:puerto][/]" y, solo hacia el propio equipo, "http://...".
bool parse_panel_url(const std::wstring& url, PanelUrl* out, std::wstring* error);

enum class Resultado {
    Ok,         // hubo respuesta HTTP válida (ver reply.http_status)
    SinRed,     // DNS, conexión, tiempo agotado o cierre inesperado
    Seguridad,  // certificado inválido o TLS imposible: nunca se envía el token
    Formato     // el servidor respondió algo que no es una respuesta válida del panel
};

struct Intercambio {
    Resultado resultado = Resultado::SinRed;
    kr_panel_reply reply = {};
    kr_status detalle = KR_OK;
    int error_sistema = 0;  // WSAGetLastError() cuando corresponde
};

// Permite abortar desde otro hilo una conexión en curso (shutdown del socket activo).
class Cancelador {
public:
    Cancelador();
    ~Cancelador();
    void activar(SOCKET s);
    void desactivar();
    void cancelar();  // seguro desde cualquier hilo

private:
    CRITICAL_SECTION cs_;
    SOCKET activo_ = INVALID_SOCKET;
    bool cancelado_ = false;
};

// Envía la petición completa y lee la respuesta. ca_pem se usa solo con https.
Intercambio panel_exchange(const PanelUrl& url, const char* ca_pem, const char* request, size_t len,
                           Cancelador* cancelador);
