// Hilo que da de alta el equipo en el panel y mantiene la señal de presencia.
#pragma once

#include "conexion.h"

#include <windows.h>

#include <string>
#include <memory>
#include <vector>

enum class Estado {
    Iniciando,
    Conectando,
    EnLinea,       // alta correcta y última señal respondida
    SinConexion,   // sin red, panel caído u ocupado: se reintenta solo
    Seguridad,     // certificado inválido: no se envía el token
    DadoDeBaja,    // el panel respondió 403 al alta
    Rechazado,     // otra respuesta inesperada del panel (400, 401, ...)
    ErrorLocal     // no se pudo crear o guardar la identidad
};

struct Vista {
    Estado estado = Estado::Iniciando;
    uint32_t codigo = 0;
    int http_status = 0;
    std::wstring account, name, accountMessage;
    bool accountBusy = false;
    std::wstring updateMessage;   // entrada 047: estado de la búsqueda de actualizaciones
    bool updateBusy = false;
};

struct Configuracion {
    PanelUrl url;
    std::wstring url_texto;
    std::string ca_pem;       // raíces de confianza (PEM)
    std::string clave_alta;   // X-Kairos-Alta, opcional
    std::wstring carpeta;     // datos del equipo
};

// Avisa a la ventana con PostMessage(ventana, mensaje, 0, 0) cada vez que cambia la vista.
bool iniciar_trabajador(const Configuracion& config, HWND ventana, UINT mensaje);
// Pide terminar, corta la conexión en curso y espera hasta espera_ms.
void detener_trabajador(DWORD espera_ms);
Vista leer_vista();
// Entrada 047: busca una versión nueva en el panel. manual = el botón de Ajustes (instala también una copia
// portable); automática = cada 6 h, solo si la app instalada está en uso y no se pidió actualizar a mano.
bool check_update(bool manual, bool queryOnly = false);
void set_auto_update(bool enabled);

// Guarda localmente antes de volver al diálogo. Solo el hilo del panel hace el envío.
bool change_access(uint32_t code, const uint8_t* proof, const char* password);

namespace panel_work {
constexpr ULONGLONG sixHours = 6ull * 3600 * 1000;
constexpr ULONGLONG tenMinutes = 10ull * 60 * 1000;
struct AccessRetry {
    ULONGLONG due = 0;  // al arrancar, buscar un cambio de la ejecución anterior
    DWORD seconds = 30;
    void failed(ULONGLONG now) {
        due = now + seconds * 1000;
        seconds = seconds >= 900 ? 1800 : seconds * 2;
    }
};
inline bool confirmed(const kr_panel_reply& reply, uint32_t code) {
    return reply.http_status == 403 || (reply.http_status == 200 && code && reply.code == code);
}
}  // namespace panel_work

// Ambos argumentos nulos solicitan cerrar sesión.
bool change_account(const char* user, const char* password);

// Una sola entrega por pedido. La contraseña no forma parte de las copias de Vista.
enum class DeviceAction { List, Connect, Reveal, Save, Link, ListAll, Unlink };  // Link: 044; ListAll: 045; Unlink: 048
struct DeviceResult {
    DeviceAction action = DeviceAction::List;
    uint32_t code = 0;
    kr_device_reply reply{};
    std::vector<kr_panel_device> devices;
    ~DeviceResult() { SecureZeroMemory(reply.password, sizeof reply.password); }
};
bool requestDevices(DeviceAction action, uint32_t code = 0, const char* password = nullptr);
std::unique_ptr<DeviceResult> takeDeviceResult();
void cancelDevices();

bool save_note(const uint8_t* session, std::string text);
enum class NoteResult { Pending, Saved, Failed };
NoteResult note_result();
