// Sesiones remotas: conexión permanente con el relay (encuentro y retransmisión) y estado de la
// sesión en curso. Una conexión multiplexa ambos roles.
#pragma once

#include "conexion.h"

#include <windows.h>

#include <array>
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

struct ClipStatus {
    std::wstring text;
    bool busy = false, managerWaiting = false;
    unsigned percent = 0;
    ULONGLONG until = 0;
};

struct EstadoSesion {
    ClipStatus clipFiles;
    EstadoRelay relay = EstadoRelay::Esperando;
    Rol rol = Rol::Ninguno;
    uint32_t generation = 0;
    uint32_t otro = 0;        // técnico: ID del equipo pedido
    std::wstring quien;       // equipo asistido: "111 222 333 · NOMBRE", verificado por el relay
    std::wstring chatName;    // 055: nombre que el técnico eligió para el chat (vacío con apps anteriores)
    bool verified = false;    // 055: el relay verificó al técnico (usuario activo del panel)
    uint32_t permisos = 0;    // pedidos (Preguntado) o concedidos (Viendo, Compartiendo)
    uint32_t platform = KR_PLATFORM_UNSPECIFIED;  // sistema remoto al recibir SESSION_ACCEPT
    uint32_t features = 0;    // solicitadas en el aviso, negociadas en la sesión activa
    kr_msg_desktop screens{};
    uint32_t privacy = KR_PRIVACY_OFF;
    bool flujo = false;       // entrada 041: KR_FEATURE_FLOW negociado (acuse de video y puntero aparte)
    std::wstring aviso;       // resultado para mostrar (rechazo, fin, corte)
    uint32_t avisos = 0;      // aumenta con cada aviso nuevo
};

struct SessionOptions {
    bool accept = true;
    uint32_t fps = 30, kbps = 8000;
    bool autoFps = false;  // entrada 047: 60 FPS con actividad (mouse o teclado), 15 en reposo
    bool privacyMode = true;
};
bool update_session_options(SessionOptions options);
struct ConfigSesiones {
    SessionOptions options;
    PanelUrl url;             // dirección del relay (https = TLS 1.3, http = solo este equipo)
    std::string ca_pem;       // raíces de confianza, las mismas del panel
    std::wstring carpeta;     // datos del equipo (identidad)
};

// mensaje: PostMessage(ventana, mensaje, 0, 0) al cambiar el estado; wParam 1 = fotograma, 2 = portapapeles.
bool iniciar_sesiones(const ConfigSesiones& config, HWND ventana, UINT mensaje);
// 055: nombre para el chat (Ajustes → Privacidad) que se envía al pedir una sesión. UTF-8, se recorta a 128 bytes.
void set_chat_name(const std::string& name);
std::string chat_name();
void detener_sesiones(DWORD espera_ms);
EstadoSesion leer_sesion();  // resumen para comprobaciones globales de actividad
std::vector<EstadoSesion> leer_sesiones();
bool leer_sesion(uint32_t generation, EstadoSesion& out);
bool take_ended(EstadoSesion& out);

// Acciones de la interfaz.
constexpr uint32_t kSessionPermissions = KR_PERM_VIEW | KR_PERM_CONTROL | KR_PERM_CLIPBOARD | KR_PERM_FILES;
uint32_t pedir_sesion(uint32_t codigo, const char* password, size_t size);
void responder_solicitud(uint32_t permissions, uint32_t generation);
void start_sharing(uint32_t generation);
bool paste_files(uint32_t generation, std::vector<std::wstring> paths, const kr_msg_input* click = nullptr);
void cancel_paste(uint32_t generation);
bool send_input(kr_msg_input event, uint32_t generation);
void send_clipboard(const std::string& text, uint32_t generation);
bool take_clipboard(std::string& text, uint32_t generation);
inline bool clipboard_allowed(const EstadoSesion& state) {
    return (state.rol == Rol::Viendo || state.rol == Rol::Compartiendo) && (state.permisos & KR_PERM_CLIPBOARD);
}
void finish_clipboard(uint32_t generation, bool success);
void terminar_sesion(uint32_t generation);
void terminar_sesiones();

// Solo el hilo de interfaz conserva el cuadro visible. El intercambio con el
// último cuadro decodificado no mantiene bloqueada la red durante el dibujo.
struct ViewerFrame {
    std::vector<uint8_t> pixels;
    uint32_t width = 0, height = 0;
    uint64_t sequence = 0;
    uint32_t bytes = 0;  // entrada 048: tamaño comprimido, para medir la tasa en el visor
};
// Entrada 041 (técnico): el cuadro con esta secuencia ya se mostró; con flujo se confirma al otro equipo.
void video_shown(uint64_t sequence, uint32_t generation);
// Entrada 041 (técnico): último puntero recibido del otro equipo. false si no hay.
bool remote_cursor(kr_msg_cursor& cursor, uint32_t generation);
void latest_frame(ViewerFrame& visible, uint32_t generation);

using SessionId = std::array<uint8_t, KR_SESSION_ID_SIZE>;
struct FinishedSession {
    SessionId wire{};
    uint32_t generation = 0, code = 0;
    std::wstring name;
};
bool take_finished(FinishedSession& out);
inline bool active_session(const EstadoSesion& state) {
    return state.rol == Rol::Viendo || state.rol == Rol::Compartiendo;
}
inline bool files_allowed(const EstadoSesion& state) {
    return active_session(state) && (state.features & KR_FEATURE_FILES) && (state.permisos & KR_PERM_FILES);
}
inline bool manager_allowed(const EstadoSesion& state) {
    return files_allowed(state) && (state.features & KR_FEATURE_FILEMANAGER) && (state.permisos & KR_PERM_VIEW);
}
inline bool clipfiles_allowed(const EstadoSesion& state) {
    return manager_allowed(state) && (state.features & KR_FEATURE_CLIPFILES);
}
inline bool file_frame_allowed(const EstadoSesion& state, const kr_msg_file& m) {
    if (!files_allowed(state)) return false;
    if (m.op <= KR_FILE_CANCEL && !m.job && !m.path_size)
        return true;  // envío manual de 051, sin ruta elegida
    if (!manager_allowed(state)) return false;
    const bool fromTech = state.rol == Rol::Compartiendo;
    if (m.op >= KR_FILE_CLIPDIR)
        return clipfiles_allowed(state) && (fromTech ? m.op == KR_FILE_CLIPDIR || m.op == KR_FILE_CLIPSET
                                                    : m.op == KR_FILE_CLIPPATH || m.op == KR_FILE_CLIPOFFER);
    if (m.op == KR_FILE_DIR || m.op == KR_FILE_BEGIN) return fromTech == !!(m.id & 1);
    if (m.op == KR_FILE_DONE) return fromTech != !!(m.id & 1);
    const bool reply = m.op == KR_FILE_PAGE || m.op == KR_FILE_RESULT || m.op == KR_FILE_CONFLICT;
    return fromTech != reply;
}
namespace transfer { struct Request; struct Reply; struct Progress; }
void manager_progress(uint32_t generation, transfer::Progress& progress);
bool manager_request(uint32_t generation, const transfer::Request& request);
bool manager_reply(uint32_t generation, transfer::Reply& reply);

inline bool chat_allowed(const EstadoSesion& state) {
    return active_session(state) && (state.features & KR_FEATURE_CHAT);
}
bool send_chat(const std::string& text, uint32_t generation);
bool take_chat(std::wstring& text, uint32_t generation);
bool send_files(std::vector<std::wstring> paths, uint32_t generation);
void cancel_file(bool sending, uint32_t id, uint32_t generation);
bool file_progress(transfer::Progress& sending, transfer::Progress& receiving, uint32_t generation);

inline bool desktop_allowed(const EstadoSesion& state, uint8_t type) {
    if (!active_session(state) || !(state.permisos & KR_PERM_VIEW)) return false;
    if (type == KR_FRAME_MONITORS) return (state.features & KR_FEATURE_MONITORS) != 0;
    if (!(state.permisos & KR_PERM_CONTROL)) return false;
    if (type == KR_FRAME_PRIVACY) return (state.features & KR_FEATURE_PRIVACY) != 0;
    return type == KR_FRAME_SYSTEM && (state.features & KR_FEATURE_SYSTEM) != 0;
}
inline bool valid_selection(const kr_msg_desktop& list, uint32_t index, uint32_t revision) {
    return list.count && list.count <= KR_MAX_MONITORS && index <= list.count && revision == list.revision;
}
inline bool privacy_expired(DWORD now, DWORD last) { return now - last >= 5000; }
bool send_desktop(uint32_t generation, uint32_t op, uint32_t index = 0, uint32_t revision = 0);
void displays_changed();

inline bool settings_allowed(const EstadoSesion& state) {
    return active_session(state) && (state.features & KR_FEATURE_SETTINGS) &&
           (state.permisos & KR_PERM_CONTROL) && (state.permisos & KR_PERM_VIEW);
}
bool send_settings(uint32_t generation, kr_msg_settings message);
bool take_settings(uint32_t generation, kr_msg_settings& message);
bool send_prechat(const kr_msg_prechat& message);
bool take_prechat(kr_msg_prechat& message);

struct ChatReminder {
    ULONGLONG next = 0;
    void received(ULONGLONG now) { if (!next) next = now + 300000; }
    void stop() { next = 0; }
    bool due(ULONGLONG now) {
        if (!next || now < next) return false;
        next = now + 300000;
        return true;
    }
};
