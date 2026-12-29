// Alta automática y señal de presencia (contrato en docs/PANEL.md).
//
// 1. Carga la identidad o crea una nueva y la guarda ANTES de llamar al panel, así cada
//    reintento usa el mismo token y el alta es idempotente: el equipo conserva su ID.
// 2. Alta en cada arranque (actualiza el inventario y confirma el ID).
// 3. Señal cada "intervalo" segundos. Sin red, reintenta con espera creciente hasta 60 s.
// El registro (registro.log) nunca contiene el token.
#include "trabajador.h"

#include "identidad.h"
#include "inventario.h"

#include <process.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {

struct Compartido {
    CRITICAL_SECTION cs;
    Vista vista;
    HWND ventana = nullptr;
    UINT mensaje = 0;
    HANDLE parar = nullptr;
    HANDLE hilo = nullptr, accountEvent = nullptr;
    HANDLE deviceEvent = nullptr;
    unsigned generation = 0;
    char devicePassword[129]{};
    std::unique_ptr<DeviceResult> pending, completed;
    char username[601]{}, password[513]{};
    Configuracion config;
    Cancelador cancelador;
};

Compartido* g = nullptr;

void publicar(Estado e, uint32_t codigo, int http_status) {
    EnterCriticalSection(&g->cs);
    const bool cambio = g->vista.estado != e || g->vista.codigo != codigo || g->vista.http_status != http_status;
    g->vista.estado = e;
    g->vista.codigo = codigo;
    g->vista.http_status = http_status;
    LeaveCriticalSection(&g->cs);
    if (cambio) PostMessageW(g->ventana, g->mensaje, 0, 0);
}

void registrar(const char* texto) {
    if (g->config.carpeta.empty()) return;
    const std::wstring ruta = g->config.carpeta + L"\\registro.log";
    WIN32_FILE_ATTRIBUTE_DATA a = {};
    if (GetFileAttributesExW(ruta.c_str(), GetFileExInfoStandard, &a) && a.nFileSizeLow > 256 * 1024) {
        MoveFileExW(ruta.c_str(), (ruta + L".anterior").c_str(), MOVEFILE_REPLACE_EXISTING);
    }
    HANDLE h = CreateFileW(ruta.c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    char linea[512];
    const int n = std::snprintf(linea, sizeof linea, "%04u-%02u-%02u %02u:%02u:%02u  %s\r\n", t.wYear, t.wMonth,
                                t.wDay, t.wHour, t.wMinute, t.wSecond, texto);
    if (n > 0) {
        DWORD escritos = 0;
        WriteFile(h, linea, static_cast<DWORD>(n < static_cast<int>(sizeof linea) ? n : sizeof linea - 1), &escritos,
                  nullptr);
    }
    CloseHandle(h);
}

// Espera interrumpible: false si hay que terminar.
bool esperar(DWORD segundos) { return WaitForSingleObject(g->parar, segundos * 1000) == WAIT_TIMEOUT; }

const char* nombre_resultado(const Intercambio& r) {
    switch (r.resultado) {
        case Resultado::Ok: return "respuesta";
        case Resultado::SinRed: return "sin conexion";
        case Resultado::Seguridad: return "conexion no segura";
        case Resultado::Formato: return "respuesta invalida";
    }
    return "?";
}

Intercambio llamar(kr_panel_op op, const Identidad& id, const kr_inventory& inv, const Inventario& info) {
    static char peticion[KR_PANEL_MAX_REQUEST];  // 16 KiB: fuera de la pila; solo la usa este hilo
    size_t n = 0;
    Intercambio r;
    const char* clave = g->config.clave_alta.empty() ? nullptr : g->config.clave_alta.c_str();
    // Hardware detallado: punteros a los textos de info, válidos durante esta llamada.
    std::vector<std::vector<kr_partition>> partes(info.discos.size());
    std::vector<kr_disk> discos;
    for (size_t i = 0; i < info.discos.size(); ++i) {
        const Disco& d = info.discos[i];
        for (const Particion& p : d.particiones) {
            partes[i].push_back({p.unidad.c_str(), p.etiqueta.c_str(), p.sistema_archivos.c_str(), p.total, p.libre});
        }
        discos.push_back({d.modelo.c_str(), d.bus.c_str(), d.capacidad, partes[i].empty() ? nullptr : partes[i].data(),
                          static_cast<uint32_t>(partes[i].size())});
    }
    std::vector<const char*> usuarios;
    for (const std::string& u : info.usuarios) {
        if (!u.empty()) usuarios.push_back(u.c_str());
    }
    kr_hardware hw = {};
    hw.manufacturer = info.fabricante.c_str();
    hw.model = info.modelo.c_str();
    hw.cpu = info.cpu.c_str();
    hw.ram = info.ram.c_str();
    hw.disks = discos.empty() ? nullptr : discos.data();
    hw.disk_count = static_cast<uint32_t>(discos.size());
    hw.users = usuarios.empty() ? nullptr : usuarios.data();
    hw.user_count = static_cast<uint32_t>(usuarios.size());
    hw.current_user = info.usuario_actual.c_str();
    r.detalle = kr_panel_build_hardware_request(op, g->config.url.host_header.c_str(), id.token, clave, &inv, &hw,
                                                peticion, sizeof peticion, &n);
    if (r.detalle == KR_ERR_BUFFER || r.detalle == KR_ERR_ARGUMENT) {
        // Inventario demasiado grande o con un texto raro: se manda lo básico, nunca se deja de dar señal.
        r.detalle = kr_panel_build_inventory_request(op, g->config.url.host_header.c_str(), id.token, clave, &inv,
                                                     info.cpu.c_str(), info.ram.c_str(), peticion, sizeof peticion, &n);
    }
    if (r.detalle != KR_OK) {
        r.resultado = Resultado::Formato;
        return r;
    }
    r = panel_exchange(g->config.url, g->config.ca_pem.c_str(), peticion, n, &g->cancelador);
    SecureZeroMemory(peticion, sizeof peticion);
    return r;
}

std::wstring wide(const char* text) {
    wchar_t result[1205]{};
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, result, 1205)) return {};
    return result;
}

void update_account(const kr_panel_reply& reply) {
    const auto account = wide(reply.account);
    const auto name = wide(reply.name);
    EnterCriticalSection(&g->cs);
    if (account != g->vista.account) cancelDevices();
    if (account != g->vista.account || !name.empty()) g->vista.name = name;
    g->vista.account = account;
    LeaveCriticalSection(&g->cs);
    PostMessageW(g->ventana, g->mensaje, 0, 0);
}

void process_account(const Identidad& id) {
    char request[KR_PANEL_MAX_REQUEST]{};
    size_t n = 0;
    EnterCriticalSection(&g->cs);
    const bool link = *g->username != 0;
    const kr_status status = kr_panel_build_account_request(g->config.url.host_header.c_str(), id.token,
        link ? g->username : nullptr, link ? g->password : nullptr, request, sizeof request, &n);
    SecureZeroMemory(g->username, sizeof g->username);
    SecureZeroMemory(g->password, sizeof g->password);
    LeaveCriticalSection(&g->cs);
    const wchar_t* message = L"Revisá el usuario y la contraseña.";
    if (status == KR_OK) {
        const auto r = panel_exchange(g->config.url, g->config.ca_pem.c_str(), request, n, &g->cancelador);
        if (r.resultado == Resultado::Seguridad) message = L"No se pudo verificar el certificado del panel.";
        else if (r.resultado != Resultado::Ok) message = L"No se pudo conectar con el panel. Volvé a intentar.";
        else if (r.reply.http_status == 401) message = L"El panel no reconoce este equipo. Verificá el registro.";
        else if (r.reply.http_status == 429) message = L"Demasiados intentos. Esperá unos minutos.";
        else if (r.reply.http_status == 403) message = link ? L"Usuario o contraseña incorrectos." : L"El panel rechazó la desvinculación.";
        else if (r.reply.http_status == 200 && r.reply.code == id.codigo && (*r.reply.account != 0) == link) {
            update_account(r.reply);
            message = link ? L"Cuenta vinculada." : L"Sesión cerrada.";
        } else message = L"El panel no pudo confirmar el cambio.";
    }
    SecureZeroMemory(request, sizeof request);
    EnterCriticalSection(&g->cs);
    g->vista.accountBusy = false;
    g->vista.accountMessage = message;
    LeaveCriticalSection(&g->cs);
    PostMessageW(g->ventana, g->mensaje, 0, 0);
}

// La ruta habitual de panel_exchange interpreta siempre una respuesta de alta y
// retiene copias al crecer el vector. Acá se lee TLS directamente en un único
// búfer acotado y se borra tanto al completar como al cancelar o fallar.
struct DeviceExchange {
    SOCKET socket = INVALID_SOCKET;
    kr_tls* tls = nullptr;
    char request[KR_PANEL_MAX_REQUEST]{};
    std::vector<uint8_t> response;
    ~DeviceExchange() {
        SecureZeroMemory(request, sizeof request);
        if (!response.empty()) SecureZeroMemory(response.data(), response.size());
        kr_tls_free(tls);
        g->cancelador.desactivar();
        if (socket != INVALID_SOCKET) closesocket(socket);
    }

    static int writeSocket(void* ctx, const uint8_t* p, size_t n) {
        const int sent = send(*static_cast<SOCKET*>(ctx), reinterpret_cast<const char*>(p),
                              n > INT_MAX ? INT_MAX : static_cast<int>(n), 0);
        return sent > 0 ? sent : -1;
    }
    static int readSocket(void* ctx, uint8_t* p, size_t n) {
        const int got = recv(*static_cast<SOCKET*>(ctx), reinterpret_cast<char*>(p),
                             n > INT_MAX ? INT_MAX : static_cast<int>(n), 0);
        return got > 0 ? got : -1;
    }

    void run(const Identidad& id, DeviceResult& result, unsigned generation) {
        const auto& url = g->config.url;
        const auto op = result.action == DeviceAction::List ? KR_DEVICE_LIST :
            result.action == DeviceAction::ListAll ? KR_DEVICE_LIST_ALL :
            result.action == DeviceAction::Save ? KR_DEVICE_SAVE :
            result.action == DeviceAction::Link ? KR_DEVICE_LINK : KR_DEVICE_VIEW;
        if (!url.https) return;
        int error = 0;
        socket = conectar_socket(url, &g->cancelador, &error);
        if (socket == INVALID_SOCKET || kr_tls_client_new_ca(url.host.c_str(), g->config.ca_pem.c_str(),
            writeSocket, readSocket, &socket, &tls) != KR_OK) return;
        const ULONGLONG deadline = GetTickCount64() + 15000;
        kr_status status = KR_WANT_IO;
        while (status == KR_WANT_IO && GetTickCount64() < deadline) status = kr_tls_handshake(tls);
        if (status != KR_OK) return;
        // Hasta que se verifique el certificado, cancelar puede borrar la clave
        // pendiente sin esperar a que terminen el DNS o la conexión.
        size_t length = 0;
        kr_status built = KR_ERR_ARGUMENT;
        EnterCriticalSection(&g->cs);
        if (g->generation == generation) {
            built = kr_panel_build_device_request(op, url.host_header.c_str(), id.token, result.code,
                op == KR_DEVICE_SAVE ? g->devicePassword : nullptr, request, sizeof request, &length);
            SecureZeroMemory(g->devicePassword, sizeof g->devicePassword);
        }
        LeaveCriticalSection(&g->cs);
        if (built != KR_OK) return;
        for (size_t sent = 0; sent < length;) {
            if (GetTickCount64() >= deadline) return;
            size_t n = 0;
            status = kr_tls_write(tls, reinterpret_cast<const uint8_t*>(request) + sent, length - sent, &n);
            if (status == KR_WANT_IO) continue;
            if (status != KR_OK || !n) return;
            sent += n;
        }
        SecureZeroMemory(request, sizeof request);
        const bool list = op == KR_DEVICE_LIST || op == KR_DEVICE_LIST_ALL;
        response.resize(list ? KR_PANEL_MAX_DEVICE_RESPONSE : KR_PANEL_MAX_RESPONSE);
        if (list) result.devices.resize(KR_PANEL_MAX_DEVICES);
        size_t used = 0;
        while (used < response.size() && GetTickCount64() < deadline) {
            size_t n = 0;
            status = kr_tls_read(tls, response.data() + used, response.size() - used, &n);
            if (status == KR_WANT_IO) continue;
            if (status != KR_OK && status != KR_CLOSED) return;
            used += n;
            const auto parsed = kr_panel_parse_device_response(op, response.data(), used, status == KR_CLOSED,
                result.devices.data(), result.devices.size(), &result.reply);
            if (parsed == KR_NEED_MORE && status != KR_CLOSED) continue;
            result.devices.resize(result.reply.count);
            return;
        }
    }
};

void processDevices(const Identidad& id) {
    EnterCriticalSection(&g->cs);
    auto work = std::move(g->pending);
    const unsigned generation = g->generation;
    LeaveCriticalSection(&g->cs);
    if (!work) return;
    try {
        DeviceExchange exchange;
        exchange.run(id, *work, generation);
    } catch (...) {
        SecureZeroMemory(&work->reply, sizeof work->reply);
    }
    EnterCriticalSection(&g->cs);
    if (generation == g->generation) {
        SecureZeroMemory(g->devicePassword, sizeof g->devicePassword);
        g->completed = std::move(work);
        PostMessageW(g->ventana, g->mensaje, 0, 0);
    }
    LeaveCriticalSection(&g->cs);
}

unsigned __stdcall hilo_principal(void*) {
    // Inventario: al arrancar y cada 10 minutos (cambia el espacio libre de los discos).
    Inventario inventario = leer_inventario();
    DWORD inventario_leido = GetTickCount();
    const std::string version = kr_version();
    kr_inventory inv = {inventario.nombre_equipo.c_str(), "windows", inventario.version_sistema.c_str(),
                        inventario.arquitectura.c_str(), version.c_str()};

    // Identidad.
    Identidad id;
    for (;;) {
        const Carga carga = cargar_identidad(g->config.carpeta, &id);
        if (carga == Carga::Ok) break;
        if (carga == Carga::Danada) {
            registrar("identidad ilegible (otro usuario o archivo danado): se aparta y se crea una nueva");
            apartar_identidad_danada(g->config.carpeta);
        }
        if (carga != Carga::Error && nueva_identidad(&id) && guardar_identidad(g->config.carpeta, id)) {
            registrar("identidad nueva creada");
            break;
        }
        registrar("no se pudo crear o guardar la identidad; reintento en 60 s");
        publicar(Estado::ErrorLocal, 0, 0);
        if (!esperar(60)) return 0;
    }
    publicar(Estado::Conectando, id.codigo, 0);

    DWORD espera_red = 5;
    DWORD intervalo = 30;
    bool registrado = false;
    bool caido = false;  // para anotar cuando vuelve la conexión
    char texto[256];
    while (WaitForSingleObject(g->parar, 0) == WAIT_TIMEOUT) {
        if (GetTickCount() - inventario_leido > 10 * 60 * 1000) {
            inventario = leer_inventario();
            inventario_leido = GetTickCount();
            inv = {inventario.nombre_equipo.c_str(), "windows", inventario.version_sistema.c_str(),
                   inventario.arquitectura.c_str(), version.c_str()};
        }
        const kr_panel_op op = registrado ? KR_PANEL_HEARTBEAT : KR_PANEL_ENROLL;
        if (op == KR_PANEL_HEARTBEAT) {
            const auto battery = readBattery();
            inv.has_battery = battery.percent >= 0;
            inv.battery = battery.percent;
            inv.charging = battery.charging;
        }
        // Entrada 045: el nombre elegido en Ajustes viaja en la próxima señal, sin esperar al inventario.
        inventario.nombre_equipo = nombre_visible();
        inv.device_name = inventario.nombre_equipo.c_str();
        const Intercambio r = llamar(op, id, inv, inventario);
        DWORD siguiente = espera_red;

        if (r.resultado == Resultado::Ok && (r.reply.http_status == 200 || r.reply.http_status == 201)) {
            update_account(r.reply);
            intervalo = r.reply.interval;
            espera_red = 5;
            siguiente = intervalo;
            if (r.reply.code != id.codigo) {
                if (!remove_access(g->config.carpeta)) registrar("no se pudo borrar la prueba del ID anterior");
                id.codigo = r.reply.code;
                if (!guardar_identidad(g->config.carpeta, id)) registrar("aviso: no se pudo guardar el ID recibido");
            }
            if (registrado && caido) registrar("conexion con el panel recuperada");
            caido = false;
            if (!registrado) {
                std::snprintf(texto, sizeof texto, "alta correcta: ID %lu%s, senal cada %lu s",
                              static_cast<unsigned long>(id.codigo), r.reply.is_new ? " (nuevo)" : "",
                              static_cast<unsigned long>(intervalo));
                registrar(texto);
            }
            registrado = true;
            publicar(Estado::EnLinea, id.codigo, r.reply.http_status);
        } else if (r.resultado == Resultado::Ok && r.reply.http_status == 403 && registrado) {
            // La señal fue rechazada: se vuelve a pedir el alta, que dirá si el equipo está de baja.
            registrar("senal rechazada (403): se repite el alta");
            registrado = false;
            siguiente = 1;
        } else if (r.resultado == Resultado::Ok && r.reply.http_status == 403) {
            registrar("el panel informa que el equipo esta dado de baja (403); reintento en 5 min");
            publicar(Estado::DadoDeBaja, id.codigo, 403);
            siguiente = 300;
        } else if (r.resultado == Resultado::Ok &&
                   (r.reply.http_status == 429 || r.reply.http_status >= 500)) {
            std::snprintf(texto, sizeof texto, "panel ocupado o sin servicio (HTTP %d); reintento en %lu s",
                          r.reply.http_status, static_cast<unsigned long>(espera_red));
            registrar(texto);
            publicar(Estado::SinConexion, id.codigo, r.reply.http_status);
            caido = true;
            espera_red = espera_red * 2 > 60 ? 60 : espera_red * 2;
        } else if (r.resultado == Resultado::Ok) {
            std::snprintf(texto, sizeof texto, "respuesta inesperada del panel (HTTP %d); reintento en 5 min",
                          r.reply.http_status);
            registrar(texto);
            publicar(Estado::Rechazado, id.codigo, r.reply.http_status);
            registrado = false;
            siguiente = 300;
        } else if (r.resultado == Resultado::Seguridad) {
            std::snprintf(texto, sizeof texto, "conexion no segura con el panel (kr_status %d); reintento en 60 s",
                          static_cast<int>(r.detalle));
            registrar(texto);
            publicar(Estado::Seguridad, id.codigo, 0);
            caido = true;
            siguiente = 60;
        } else {
            std::snprintf(texto, sizeof texto, "%s (kr_status %d, error %d); reintento en %lu s", nombre_resultado(r),
                          static_cast<int>(r.detalle), r.error_sistema, static_cast<unsigned long>(espera_red));
            registrar(texto);
            publicar(Estado::SinConexion, id.codigo, 0);
            caido = true;
            espera_red = espera_red * 2 > 60 ? 60 : espera_red * 2;
        }
        const ULONGLONG deadline = GetTickCount64() + siguiente * 1000;
        HANDLE signals[] = {g->parar, g->accountEvent, g->deviceEvent};
        for (;;) {
            const ULONGLONG now = GetTickCount64();
            if (now >= deadline) break;
            const DWORD event = WaitForMultipleObjects(3, signals, FALSE, static_cast<DWORD>(deadline - now));
            if (event == WAIT_OBJECT_0 + 1) process_account(id);
            else if (event == WAIT_OBJECT_0 + 2) processDevices(id);
            else break;
        }
    }
    borrar(&id);
    return 0;
}

}  // namespace

bool iniciar_trabajador(const Configuracion& config, HWND ventana, UINT mensaje) {
    if (g != nullptr) return false;
    g = new Compartido();
    InitializeCriticalSection(&g->cs);
    g->config = config;
    g->ventana = ventana;
    g->mensaje = mensaje;
    g->parar = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g->accountEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    g->deviceEvent = CreateEventW(nullptr, FALSE, FALSE, nullptr);
    if (!g->parar || !g->accountEvent || !g->deviceEvent) return false;
    g->hilo = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, hilo_principal, nullptr, 0, nullptr));
    return g->hilo != nullptr;
}

void detener_trabajador(DWORD espera_ms) {
    if (g == nullptr) return;
    cancelDevices();
    if (g->parar != nullptr) SetEvent(g->parar);
    g->cancelador.cancelar();
    if (g->hilo != nullptr) {
        // Si no terminó a tiempo, el proceso sale igual; no se libera lo que el hilo pueda usar.
        if (WaitForSingleObject(g->hilo, espera_ms) != WAIT_OBJECT_0) return;
        CloseHandle(g->hilo);
    }
    SecureZeroMemory(g->password, sizeof g->password);
    if (g->accountEvent) CloseHandle(g->accountEvent);
    if (g->deviceEvent) CloseHandle(g->deviceEvent);
    if (g->parar != nullptr) CloseHandle(g->parar);
    DeleteCriticalSection(&g->cs);
    delete g;
    g = nullptr;
}

bool change_account(const char* user, const char* password) {
    if (!g || !g->config.url.https || (!user != !password) ||
        (user && (!*user || !*password || std::strlen(user) >= sizeof g->username ||
                  std::strlen(password) >= sizeof g->password))) return false;
    EnterCriticalSection(&g->cs);
    const bool ready = g->vista.estado == Estado::EnLinea && !g->vista.accountBusy && g->accountEvent;
    if (ready) {
        if (user) {
            strcpy_s(g->username, user);
            strcpy_s(g->password, password);
        }
        g->vista.accountBusy = true;
        g->vista.accountMessage = L"Consultando al panel…";
        SetEvent(g->accountEvent);
    }
    LeaveCriticalSection(&g->cs);
    return ready;
}

void cancelDevices() {
    if (!g) return;
    EnterCriticalSection(&g->cs);
    ++g->generation;
    SecureZeroMemory(g->devicePassword, sizeof g->devicePassword);
    g->pending.reset();
    g->completed.reset();
    LeaveCriticalSection(&g->cs);
}

bool requestDevices(DeviceAction action, uint32_t code, const char* password) {
    if (!g || !g->config.url.https || (action == DeviceAction::Save) != (password != nullptr) ||
        (password && std::strlen(password) > 128) ||
        (action == DeviceAction::List || action == DeviceAction::ListAll ? code != 0 :
                                                                             code < 100000000 || code > 999999999))
        return false;
    auto job = std::make_unique<DeviceResult>();
    job->action = action;
    job->code = code;
    EnterCriticalSection(&g->cs);
    const bool ready = !g->vista.account.empty() && !g->vista.accountBusy && g->deviceEvent;
    if (ready) {
        ++g->generation;
        SecureZeroMemory(g->devicePassword, sizeof g->devicePassword);
        if (password) strcpy_s(g->devicePassword, password);
        g->completed.reset();
        g->pending = std::move(job);
        SetEvent(g->deviceEvent);
    }
    LeaveCriticalSection(&g->cs);
    return ready;
}

std::unique_ptr<DeviceResult> takeDeviceResult() {
    if (!g) return {};
    EnterCriticalSection(&g->cs);
    auto result = std::move(g->completed);
    LeaveCriticalSection(&g->cs);
    return result;
}

Vista leer_vista() {
    Vista v;
    if (g == nullptr) return v;
    EnterCriticalSection(&g->cs);
    v = g->vista;
    LeaveCriticalSection(&g->cs);
    return v;
}
