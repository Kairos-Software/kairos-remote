// Sesiones remotas: conexión permanente con el relay (encuentro y retransmisión) y estado de la
// sesión en curso. Una sola sesión por vez, como técnico o como equipo asistido.
#pragma once

#include "conexion.h"

#include <windows.h>

#include <string>
#include <vector>

enum class EstadoRelay { Esperando, Conectando, Conectado };

enum class Rol {
    Ninguno,
    Pidiendo,      // técnico: esperando que el otro equipo acepte
    Viendo,        // técnico: sesión aceptada, recibe la pantalla
    Preguntado,    // equipo asistido: hay una solicitud esperando respuesta
    Preparando,    // autorización recibida, falta mostrar la barra local
    Compartiendo   // equipo asistido: está enviando su pantalla
};

struct EstadoSesion {
    EstadoRelay relay = EstadoRelay::Esperando;
    Rol rol = Rol::Ninguno;
    uint32_t generation = 0;
    uint32_t otro = 0;        // técnico: ID del equipo pedido
    std::wstring quien;       // equipo asistido: "111 222 333 · NOMBRE", verificado por el relay
    uint32_t permisos = 0;    // pedidos (Preguntado) o concedidos (Viendo, Compartiendo)
    uint32_t platform = KR_PLATFORM_UNSPECIFIED;  // sistema remoto al recibir SESSION_ACCEPT
    std::wstring aviso;       // resultado para mostrar (rechazo, fin, corte)
    uint32_t avisos = 0;      // aumenta con cada aviso nuevo
};

struct ConfigSesiones {
    PanelUrl url;             // dirección del relay (https = TLS 1.3, http = solo este equipo)
    std::string ca_pem;       // raíces de confianza, las mismas del panel
    std::wstring carpeta;     // datos del equipo (identidad)
};

// mensaje: PostMessage(ventana, mensaje, 0, 0) al cambiar el estado; wParam 1 = fotograma, 2 = portapapeles.
bool iniciar_sesiones(const ConfigSesiones& config, HWND ventana, UINT mensaje);
void detener_sesiones(DWORD espera_ms);
EstadoSesion leer_sesion();

// Acciones de la interfaz.
constexpr uint32_t kSessionPermissions = KR_PERM_VIEW | KR_PERM_CONTROL | KR_PERM_CLIPBOARD;
bool pedir_sesion(uint32_t codigo, const char* password, size_t size);
void responder_solicitud(uint32_t permissions, uint32_t generation);
void start_sharing(uint32_t generation);
bool send_input(kr_msg_input event, uint32_t generation);
void send_clipboard(const std::string& text, uint32_t generation);
bool take_clipboard(std::string& text, uint32_t generation);
inline bool clipboard_allowed(const EstadoSesion& state) {
    return (state.rol == Rol::Viendo || state.rol == Rol::Compartiendo) && (state.permisos & KR_PERM_CLIPBOARD);
}
void terminar_sesion();

// Último fotograma recibido (técnico), BGRA de arriba abajo, sin relleno entre filas. Llama a
// dibujar con el bloqueo tomado: no hay copia.
template <typename F>
void con_fotograma(F dibujar);
void bloquear_fotograma(const std::vector<uint8_t>** bgra, uint32_t* ancho, uint32_t* alto);
void liberar_fotograma();

template <typename F>
void con_fotograma(F dibujar) {
    const std::vector<uint8_t>* bgra = nullptr;
    uint32_t ancho = 0, alto = 0;
    bloquear_fotograma(&bgra, &ancho, &alto);
    dibujar(*bgra, ancho, alto);
    liberar_fotograma();
}
