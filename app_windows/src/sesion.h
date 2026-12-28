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
    Compartiendo   // equipo asistido: está enviando su pantalla
};

struct EstadoSesion {
    EstadoRelay relay = EstadoRelay::Esperando;
    Rol rol = Rol::Ninguno;
    uint32_t otro = 0;        // técnico: ID del equipo pedido
    std::wstring quien;       // equipo asistido: "111 222 333 · NOMBRE", verificado por el relay
    uint32_t permisos = 0;    // pedidos (Preguntado) o concedidos (Viendo, Compartiendo)
    std::wstring aviso;       // resultado para mostrar (rechazo, fin, corte)
    uint32_t avisos = 0;      // aumenta con cada aviso nuevo
};

struct ConfigSesiones {
    PanelUrl url;             // dirección del relay (https = TLS 1.3, http = solo este equipo)
    std::string ca_pem;       // raíces de confianza, las mismas del panel
    std::wstring carpeta;     // datos del equipo (identidad)
};

// mensaje: PostMessage(ventana, mensaje, 0, 0) al cambiar el estado; wParam 1 = fotograma nuevo.
bool iniciar_sesiones(const ConfigSesiones& config, HWND ventana, UINT mensaje);
void detener_sesiones(DWORD espera_ms);
EstadoSesion leer_sesion();

// Acciones de la interfaz.
bool pedir_sesion(uint32_t codigo);          // false si no hay conexión con el relay o ya hay sesión
void responder_solicitud(bool aceptar);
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
