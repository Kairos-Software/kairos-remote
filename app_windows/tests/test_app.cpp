// Pruebas de la app Win32: dirección del panel, identidad con DPAPI, inventario e
// intercambio HTTP completo contra un servidor local de prueba (sin TLS; el TLS lo prueba el motor).
#include "conexion.h"
#include "control.h"
#include "identidad.h"
#include "inventario.h"
#include "teclado_android.h"
#include "tramas.h"

#include <windows.h>
#include <process.h>

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FALLA %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                   \
        }                                                                 \
    } while (0)

namespace {

void test_android_keyboard() {
    const uint32_t printable[] = {'A', 'Z', '0', '9', VK_SPACE, VK_OEM_1, VK_OEM_PLUS, VK_OEM_7,
                                  VK_OEM_102, VK_NUMPAD1, VK_ADD, VK_DIVIDE, VK_PACKET, VK_PROCESSKEY};
    for (uint32_t key : printable) {
        CHECK(!android_send_key(key, false, false));
        CHECK(!android_send_key(key, true, true));  // AltGr
    }
    for (char key : {'A', 'C', 'X', 'V'}) CHECK(android_send_key(key, true, false));
    CHECK(!android_send_key(0xc1, false, false, '/'));  // VK_ABNT_C1
    CHECK(android_send_key(VK_RETURN, false, false, '\r'));
    CHECK(android_send_key('C', true, false, 'C') && !android_send_key('C', true, true, 'C'));
    const uint32_t special[] = {VK_ESCAPE, VK_BACK, VK_DELETE, VK_RETURN, VK_TAB, VK_LEFT, VK_UP, VK_RIGHT,
                                VK_DOWN, VK_HOME, VK_END, VK_PRIOR, VK_NEXT, VK_F1, VK_F12, VK_LWIN, VK_RWIN,
                                VK_APPS, VK_CONTROL, VK_RCONTROL, VK_SHIFT, VK_MENU, VK_RMENU, VK_BROWSER_BACK};
    for (uint32_t key : special) CHECK(android_send_key(key, false, false));
    CHECK(!android_send_key(0, false, false) && !android_send_key(255, true, false));

    AndroidText text;
    kr_msg_input event{};
    for (unsigned i = 0; i < 32; ++i) CHECK(!text.append(i, false, event));
    CHECK(!text.append(0x7f, false, event) && !text.append(0x10000, false, event));
    CHECK(!text.append('A', true, event));
    CHECK(text.append(' ', false, event) && !std::strcmp(event.text, " "));
    CHECK(text.append(L'ñ', false, event) && event.kind == KR_INPUT_TEXT && !std::strcmp(event.text, "ñ"));
    CHECK(text.append(L'€', false, event) && !std::strcmp(event.text, "€"));
    CHECK(!text.append(0xde00, false, event));  // bajo suelto
    CHECK(!text.append(0xd83d, false, event));
    CHECK(text.append('a', false, event) && !std::strcmp(event.text, "a"));
    CHECK(!text.append(0xd83d, false, event) && !text.append(VK_RETURN, false, event));
    CHECK(!text.append(0xde00, false, event));
    CHECK(!text.append(0xd800, false, event) && !text.append(0xd83d, false, event));
    CHECK(text.append(0xde00, false, event) && !std::strcmp(event.text, "😀"));
    CHECK(!text.append(0xde00, false, event));
    for (uint32_t key : {0xa6u, 0xacu, 0x5du, 0u}) {
        std::vector<kr_msg_input> events;
        android_navigation(key, [&](kr_msg_input m) { events.push_back(m); return true; });
        if (!key) CHECK(events.empty());
        else CHECK(events.size() == 2 && events[0].kind == KR_INPUT_KEY_DOWN && events[0].key == key &&
                   events[1].kind == KR_INPUT_KEY_UP && events[1].key == key);
    }
}

void test_viewer_rotation() {
    const RECT portrait = viewer_image_rect(1280, 772, 52, 720, 1600);
    CHECK(portrait.left == 478 && portrait.right == 802 && portrait.top == 52 && portrait.bottom == 772);
    kr_msg_input m{};
    CHECK(!normalize_point(portrait, {477, 412}, false, m));  // banda izquierda
    CHECK(normalize_point(portrait, {478, 52}, false, m) && !m.x && !m.y);
    CHECK(normalize_point(portrait, {801, 771}, false, m) && m.x == 65535 && m.y == 65535);
    const RECT landscape = viewer_image_rect(1280, 772, 52, 1600, 720);
    CHECK(landscape.left == 0 && landscape.right == 1280 && landscape.top == 124 && landscape.bottom == 700);
    CHECK(!normalize_point(landscape, {478, 52}, false, m));  // ahora es la banda superior
    CHECK(normalize_point(landscape, {0, 124}, false, m) && !m.x && !m.y);
    CHECK(normalize_point(landscape, {1279, 699}, false, m) && m.x == 65535 && m.y == 65535);
    CHECK(!normalize_point(viewer_image_rect(1280, 52, 52, 640, 360), {}, true, m));
    CHECK(!normalize_point(viewer_image_rect(1280, 772, 52, 0, 360), {}, true, m));
}

void test_relay_url() {
    PanelUrl u;
    std::wstring e;
    CHECK(parse_relay_url(L"tls://kairosremote.grupokairosarg.com:8443", &u, &e));
    CHECK(u.https && u.port == 8443 && u.host == "kairosremote.grupokairosarg.com" && !u.loopback);
    CHECK(parse_relay_url(L"tcp://127.0.0.1:8443", &u, &e) && !u.https && u.loopback && u.port == 8443);
    CHECK(parse_relay_url(L"tls://[::1]:9000", &u, &e) && u.host == "::1" && u.port == 9000);
    const wchar_t* malas[] = {L"https://servidor:8443", L"tls://servidor", L"tls://[::1]", L"tcp://10.0.0.5:8443",
                              L"tls://servidor:0", L"tls://servidor:99999", L"tls://servidor:8443/ruta",
                              L"tls://usuario@servidor:8443", L"", L"tls://"};
    for (const wchar_t* m : malas) {
        e.clear();
        CHECK(!parse_relay_url(m, &u, &e) && !e.empty());
    }
    PanelUrl panel;
    CHECK(parse_panel_url(L"https://kairosremote.grupokairosarg.com", &panel, &e));
    const PanelUrl r = relay_del_panel(panel);
    CHECK(r.https && r.port == kPuertoRelay && r.host == panel.host &&
          r.host_header == "kairosremote.grupokairosarg.com:8443");
    CHECK(parse_panel_url(L"http://127.0.0.1:8770", &panel, &e));
    CHECK(!relay_del_panel(panel).https && relay_del_panel(panel).loopback && relay_del_panel(panel).port == 8443);
}

void test_tramas() {
    const uint8_t carga[] = {1, 2, 3, 4, 5};
    std::vector<uint8_t> flujo = armar_trama(KR_FRAME_PING, nullptr, 0);
    const std::vector<uint8_t> otra = armar_trama(KR_FRAME_VIDEO, carga, sizeof carga);
    CHECK(flujo.size() == KR_FRAME_HEADER_SIZE && otra.size() == KR_FRAME_HEADER_SIZE + sizeof carga);
    flujo.insert(flujo.end(), otra.begin(), otra.end());

    // Llegan de a un byte: las dos tramas salen completas y en orden.
    LectorTramas l;
    uint8_t tipo = 0;
    std::vector<uint8_t> c;
    int vistas = 0;
    for (const uint8_t b : flujo) {
        CHECK(l.agregar(&b, 1));
        while (l.siguiente(&tipo, &c)) {
            ++vistas;
            if (vistas == 1) CHECK(tipo == KR_FRAME_PING && c.empty());
            if (vistas == 2) CHECK(tipo == KR_FRAME_VIDEO && c.size() == 5 && c[4] == 5);
        }
    }
    CHECK(vistas == 2 && l.pendientes() == 0);

    // Flujos inválidos: se detectan apenas llega el byte malo, sin esperar la trama completa.
    const uint8_t no_kairos[] = {'G', 'E', 'T'};
    LectorTramas l2;
    CHECK(!l2.agregar(no_kairos, 3) && l2.error() && !l2.siguiente(&tipo, &c));
    const uint8_t version_mala[] = {'K', 'R', 9};
    LectorTramas l3;
    CHECK(!l3.agregar(version_mala, 3));
    const uint8_t tipo_malo[] = {'K', 'R', 1, 99};
    LectorTramas l4;
    CHECK(!l4.agregar(tipo_malo, 4));
    const uint8_t enorme[] = {'K', 'R', 1, KR_FRAME_VIDEO, 0x7F, 0xFF, 0xFF, 0xFF};
    LectorTramas l5;
    CHECK(!l5.agregar(enorme, sizeof enorme));
    // Basura después de una trama válida también corta.
    LectorTramas l6;
    std::vector<uint8_t> mixto = armar_trama(KR_FRAME_PING, nullptr, 0);
    mixto.push_back('X');
    CHECK(!l6.agregar(mixto.data(), mixto.size()) || !l6.siguiente(&tipo, &c) || !l6.agregar(no_kairos, 1));
    CHECK(armar_trama(KR_FRAME_VIDEO, carga, KR_MAX_PAYLOAD + 1).empty());
}

void test_inventario_detallado() {
    const Inventario inv = leer_inventario();
    CHECK(!inv.usuario_actual.empty());
    CHECK(!inv.discos.empty());
    bool hay_particion = false;
    for (const Disco& d : inv.discos) {
        for (const Particion& p : d.particiones) {
            hay_particion = hay_particion || (!p.unidad.empty() && p.total > 0);
            CHECK(p.libre <= p.total);
        }
    }
    CHECK(hay_particion);  // la unidad del sistema siempre es fija
    std::printf("inventario: %u discos, %u usuarios, equipo \"%s %s\"\n", static_cast<unsigned>(inv.discos.size()),
                static_cast<unsigned>(inv.usuarios.size()), inv.fabricante.c_str(), inv.modelo.c_str());
    const char crudo[] = "  Samsung\x01  SSD\t 870   ";
    CHECK(limpiar_ascii(crudo, sizeof crudo) == "Samsung SSD 870");
    CHECK(limpiar_ascii("        ", 8).empty());
    CHECK(std::string(nombre_bus(17)) == "NVMe" && std::string(nombre_bus(11)) == "SATA" && nombre_bus(99)[0] == 0);
    std::printf("inventario: serie \"%s\", parte \"%s\", office \"%s\"\n", inv.serie.c_str(), inv.parte.c_str(),
                inv.office.c_str());

    // Entrada 054: SMBIOS tipo 1. Primero una estructura tipo 0 (BIOS) con un texto, después la del sistema.
    const unsigned char tabla[] = {
        0, 5, 0, 0, 1, 'A', 'M', 'I', 0, 0,
        1, 0x1B, 1, 0, 1, 2, 3, 4,  // fabricante 1, modelo 2, versión 3, serie 4
        0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 5, 0,  // UUID, despertar, SKU 5
        'H', 'P', 0, 'H', 'P', ' ', 'P', 'r', 'o', 'D', 'e', 's', 'k', 0, '1', '.', '0', 0,
        '5', 'C', 'D', '1', '2', '3', '4', 'X', 'Y', 'Z', 0, '2', 'U', 'X', '6', '1', 'L', 'A', '#', 'A', 'B', 'M', 0, 0,
        127, 4, 0, 0, 0, 0};
    SmbiosSystem s = parseSmbiosSystem(tabla, sizeof tabla);
    CHECK(s.fabricante == "HP" && s.modelo == "HP ProDesk" && s.serie == "5CD1234XYZ" && s.parte == "2UX61LA#ABM");
    // Textos de relleno, índices fuera de rango y estructuras truncadas.
    unsigned char relleno[] = {1, 0x1B, 1, 0, 1, 9, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 6, 0, 0,
                               'T', 'o', ' ', 'b', 'e', ' ', 'f', 'i', 'l', 'l', 'e', 'd', ' ', 'b', 'y', ' ', 'O', '.',
                               'E', '.', 'M', '.', 0, '0', '0', '0', '0', '0', '0', 0, 0};
    s = parseSmbiosSystem(relleno, sizeof relleno);
    CHECK(s.fabricante.empty() && s.modelo.empty() && s.serie.empty() && s.parte.empty());
    CHECK(parseSmbiosSystem(relleno, 10).serie.empty());
    CHECK(parseSmbiosSystem(nullptr, 100).serie.empty());
    const unsigned char corta[] = {1, 2, 0, 0};  // longitud menor que el encabezado
    CHECK(parseSmbiosSystem(corta, sizeof corta).modelo.empty());
    CHECK(genericSmbiosText("Default string") && genericSmbiosText("System Serial Number") && genericSmbiosText("FFFFFFFF"));
    CHECK(!genericSmbiosText("PF2ABCDE") && !genericSmbiosText("20L5S0XX00"));

    CHECK(isOfficeProduct(L"Microsoft Office Hogar y Empresas 2019 - es-es"));
    CHECK(isOfficeProduct(L"Microsoft 365 Apps para empresas - es-es"));
    CHECK(isOfficeProduct(L"Microsoft Office Professional Plus 2010"));
    CHECK(!isOfficeProduct(L"Microsoft Office Proofing Tools 2016 - Español"));
    CHECK(!isOfficeProduct(L"Microsoft Office Profesional Plus 2019 - es-es.proof"));  // visto en una PC real
    CHECK(!isOfficeProduct(L"Microsoft Office 2010 Language Pack"));
    CHECK(!isOfficeProduct(L"Microsoft Visual C++ 2015 Redistributable"));
    CHECK(!isOfficeProduct(L"LibreOffice 7.6"));
    CHECK(!isOfficeProduct(L""));
    CHECK(joinOffice({L"Microsoft Office Standard 2016", L"Microsoft Office Standard 2016", L"Microsoft 365"},
                     {L"16.0.4266.1001", L"16.0.4266.1001", L""}) ==
          "Microsoft Office Standard 2016 (16.0.4266.1001); Microsoft 365");
    CHECK(joinOffice({std::wstring(300, L'x')}, {L"1"}).empty());  // nunca más de 255
}

void test_url() {
    PanelUrl u;
    std::wstring e;
    CHECK(parse_panel_url(L"https://kairosremote.grupokairosarg.com", &u, &e));
    CHECK(u.https && u.port == 443 && u.host == "kairosremote.grupokairosarg.com" &&
          u.host_header == "kairosremote.grupokairosarg.com" && !u.loopback);
    CHECK(parse_panel_url(L"https://Panel.Ejemplo.com:8443/", &u, &e));
    CHECK(u.host == "panel.ejemplo.com" && u.port == 8443 && u.host_header == "panel.ejemplo.com:8443");
    CHECK(parse_panel_url(L"http://127.0.0.1:8770", &u, &e));
    CHECK(!u.https && u.loopback && u.host_header == "127.0.0.1:8770");
    CHECK(parse_panel_url(L"http://localhost", &u, &e) && u.port == 80 && u.host_header == "localhost");
    CHECK(parse_panel_url(L"https://[::1]:8771", &u, &e));
    CHECK(u.host == "::1" && u.host_header == "[::1]:8771" && u.loopback);

    const wchar_t* malas[] = {
        L"http://kairosremote.grupokairosarg.com",  // sin cifrar hacia afuera
        L"http://192.168.0.10:8770",
        L"ftp://panel",
        L"kairosremote.grupokairosarg.com",
        L"https://",
        L"https://panel/api",
        L"https://usuario@panel",
        L"https://panel:0",
        L"https://panel:65536",
        L"https://panel:80a",
        L"https://panel:123456",
        L"https://pa nel",
        L"https://panel\r\nX: 1",
        L"https://[::1",
        L"https://[::1]x",
    };
    for (const wchar_t* m : malas) {
        e.clear();
        CHECK(!parse_panel_url(m, &u, &e));
        CHECK(!e.empty());
    }
    std::printf("direcciones del panel: correctas e inválidas\n");
}

std::wstring carpeta_temporal() {
    wchar_t base[MAX_PATH];
    GetTempPathW(MAX_PATH, base);
    wchar_t nombre[64];
    swprintf(nombre, 64, L"kairos_prueba_%lu_%lu", GetCurrentProcessId(), GetTickCount());
    return std::wstring(base) + nombre;
}

void borrar_carpeta(const std::wstring& c) {
    const wchar_t* archivos[] = {L"\\identidad.bin", L"\\identidad.bin.danado", L"\\identidad.bin.nuevo"};
    for (const wchar_t* a : archivos) DeleteFileW((c + a).c_str());
    RemoveDirectoryW(c.c_str());
}

void test_identidad() {
    const std::wstring c = carpeta_temporal() + L"\\sub\\equipo";  // también crea carpetas intermedias
    Identidad id;
    CHECK(cargar_identidad(c, &id) == Carga::NoExiste);
    Identidad nueva;
    CHECK(nueva_identidad(&nueva));
    Identidad otra;
    CHECK(nueva_identidad(&otra));
    CHECK(std::memcmp(nueva.token, otra.token, sizeof nueva.token) != 0);
    CHECK(guardar_identidad(c, nueva));
    CHECK(cargar_identidad(c, &id) == Carga::Ok);

    uint8_t proof[32] = {1, 2, 3}, loaded[32]{};
    CHECK(!save_access(c, 0, proof));
    CHECK(!load_access(c, 123456789, loaded));
    const bool saved = save_access(c, 123456789, proof);
    if (!saved) std::printf("DPAPI de acceso: error de Windows %lu\n", GetLastError());
    CHECK(saved);
    CHECK(load_access(c, 123456789, loaded) && !std::memcmp(proof, loaded, 32));
    CHECK(!load_access(c, 123456788, loaded) && loaded[0] == 0);
    CHECK(remove_access(c) && !load_access(c, 123456789, loaded));
    CHECK(remove_access(c));
    // Entrada 054: contraseña pendiente de enviar al panel, cifrada junto con la prueba.
    uint8_t pendingProof[32]{};
    char pending[129]{};
    CHECK(!save_pending_access(c, 123456789, nullptr, "sin-prueba"));
    CHECK(!save_pending_access(c, 123456789, proof, ""));
    CHECK(save_pending_access(c, 123456789, proof, "Clave-ñ-123"));
    CHECK(load_access(c, 123456789, loaded) && !std::memcmp(proof, loaded, 32));  // ya sirve para autorizar
    CHECK(load_pending_access(c, 123456789, pendingProof, pending) == Carga::Ok &&
          std::string(pending) == "Clave-ñ-123" && !std::memcmp(proof, pendingProof, 32));
    CHECK(load_pending_access(c, 123456788, pendingProof, pending) != Carga::Ok && !pending[0]);
    CHECK(save_access(c, 123456789, proof));  // enviada: queda solo la prueba
    CHECK(load_pending_access(c, 123456789, pendingProof, pending) == Carga::NoExiste);
    CHECK(save_pending_access(c, 123456789, nullptr, ""));  // baja pendiente
    CHECK(!load_access(c, 123456789, loaded));              // nunca autoriza
    CHECK(load_pending_access(c, 123456789, pendingProof, pending) == Carga::Ok && !pending[0]);
    CHECK(!save_pending_access(c, 123456789, proof, std::string(129, 'x').c_str()));
    CHECK(remove_access(c));
    CHECK(std::memcmp(id.token, nueva.token, sizeof id.token) == 0 && id.codigo == 0);

    nueva.codigo = 778177712u;
    CHECK(guardar_identidad(c, nueva));
    CHECK(cargar_identidad(c, &id) == Carga::Ok && id.codigo == 778177712u);

    // El archivo está cifrado: el token no aparece en claro.
    HANDLE h = CreateFileW((c + L"\\identidad.bin").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                           0, nullptr);
    CHECK(h != INVALID_HANDLE_VALUE);
    std::vector<uint8_t> datos(4096);
    DWORD n = 0;
    ReadFile(h, datos.data(), static_cast<DWORD>(datos.size()), &n, nullptr);
    CloseHandle(h);
    datos.resize(n);
    bool en_claro = false;
    for (size_t i = 0; i + sizeof nueva.token <= datos.size(); ++i) {
        if (std::memcmp(&datos[i], nueva.token, sizeof nueva.token) == 0) en_claro = true;
    }
    CHECK(n > 0 && !en_claro);

    // Archivo dañado: se detecta, se aparta y se puede crear otro.
    h = CreateFileW((c + L"\\identidad.bin").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    DWORD w = 0;
    WriteFile(h, "basura que no es DPAPI", 22, &w, nullptr);
    CloseHandle(h);
    CHECK(cargar_identidad(c, &id) == Carga::Danada);
    CHECK(id.codigo == 0);
    apartar_identidad_danada(c);
    CHECK(cargar_identidad(c, &id) == Carga::NoExiste);
    CHECK(GetFileAttributesW((c + L"\\identidad.bin.danado").c_str()) != INVALID_FILE_ATTRIBUTES);
    CHECK(!guardar_identidad(L"", nueva));

    borrar(&nueva);
    uint8_t cero = 0;
    for (const uint8_t b : nueva.token) cero |= b;
    CHECK(cero == 0 && nueva.codigo == 0);
    borrar_carpeta(c);
    RemoveDirectoryW(c.substr(0, c.rfind(L'\\')).c_str());
    RemoveDirectoryW(c.substr(0, c.rfind(L'\\', c.rfind(L'\\') - 1)).c_str());
    std::printf("identidad con DPAPI: guardar, leer, cifrado y archivo dañado\n");
}

void test_battery() {
    CHECK(batteryStatus(128, 90, 1).percent == -1);
    CHECK(batteryStatus(255, 23, 0).percent == -1);
    CHECK(batteryStatus(0, 255, 1).percent == -1);
    CHECK(batteryStatus(1, 101, 0).percent == -1);
    CHECK(batteryStatus(8, 0, 1).percent == 0 && batteryStatus(8, 0, 1).charging);
    CHECK(batteryStatus(1, 100, 0).percent == 100 && !batteryStatus(1, 100, 0).charging);
    CHECK(!batteryStatus(8, 87, 255).charging);
    const auto power = readBattery();
    CHECK(power.percent >= -1 && power.percent <= 100);
    std::printf("batería: %d, cargador: %d\n", power.percent, static_cast<int>(power.charging));
}

void testDeviceName() {
    CHECK(setDeviceName(L"") && nombre_visible() == utf8(windowsDeviceName()));
    CHECK(setDeviceName(L"Recepción 東京") && nombre_visible() == "Recepción 東京");
    CHECK(leer_inventario().nombre_equipo == nombre_visible());
    for (const auto& bad : {std::wstring(L"PC\n2"), std::wstring(L"PC\t"), std::wstring(L"a\0b", 3),
                            std::wstring(1, 127), std::wstring(1, 0x85), std::wstring(1, 0xd800),
                            std::wstring(1, 0xdc00), std::wstring(L"\xd800X")}) {
        CHECK(!setDeviceName(bad) && nombre_visible() == "Recepción 東京");
    }
    std::wstring name;
    for (int i = 0; i < 64; ++i) name += L"\U0001f4bb";
    CHECK(setDeviceName(name + L"extra") && nombre_visible() == utf8(name) && nombre_visible().size() == 256);
    CHECK(setDeviceName(L"") && nombre_visible() == utf8(windowsDeviceName()));
    std::printf("nombre del equipo: %s\n", failures ? "revisar resultados" : "OK");
}

void test_inventario() {
    const Inventario inv = leer_inventario();
    CHECK(!inv.nombre_equipo.empty());
    CHECK(inv.version_sistema.rfind("Windows", 0) == 0);
    CHECK(inv.arquitectura == "x86" || inv.arquitectura == "x64" || inv.arquitectura == "arm64" ||
          inv.arquitectura == "arm");
    std::printf("inventario: %s | %s | %s\n", inv.nombre_equipo.c_str(), inv.version_sistema.c_str(),
                inv.arquitectura.c_str());
}

// ---- Servidor HTTP mínimo de prueba ---------------------------------------------------

struct Servidor {
    SOCKET escucha = INVALID_SOCKET;
    unsigned short puerto = 0;
    std::string respuesta;  // lo que envía al recibir la petición completa
    std::string recibido;
    HANDLE hilo = nullptr;
};

unsigned __stdcall atender(void* p) {
    auto* s = static_cast<Servidor*>(p);
    SOCKET c = accept(s->escucha, nullptr, nullptr);
    if (c == INVALID_SOCKET) return 0;
    char buf[4096];
    for (;;) {
        const int n = recv(c, buf, sizeof buf, 0);
        if (n <= 0) break;
        s->recibido.append(buf, static_cast<size_t>(n));
        const size_t fin = s->recibido.find("\r\n\r\n");
        if (fin == std::string::npos) continue;
        const size_t cl = s->recibido.find("Content-Length: ");
        const size_t largo = cl == std::string::npos ? 0 : std::strtoul(s->recibido.c_str() + cl + 16, nullptr, 10);
        if (s->recibido.size() >= fin + 4 + largo) break;
    }
    if (!s->respuesta.empty()) send(c, s->respuesta.data(), static_cast<int>(s->respuesta.size()), 0);
    shutdown(c, SD_SEND);
    closesocket(c);
    return 0;
}

bool iniciar(Servidor* s, const std::string& respuesta) {
    s->respuesta = respuesta;
    s->escucha = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    a.sin_port = 0;
    if (bind(s->escucha, reinterpret_cast<sockaddr*>(&a), sizeof a) != 0 || listen(s->escucha, 1) != 0) return false;
    int len = sizeof a;
    getsockname(s->escucha, reinterpret_cast<sockaddr*>(&a), &len);
    s->puerto = ntohs(a.sin_port);
    s->hilo = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, atender, s, 0, nullptr));
    return s->hilo != nullptr;
}

void terminar(Servidor* s) {
    WaitForSingleObject(s->hilo, 10000);
    CloseHandle(s->hilo);
    closesocket(s->escucha);
}

Intercambio pedir(const std::string& respuesta, Servidor* s) {
    Intercambio r;
    if (!iniciar(s, respuesta)) return r;
    PanelUrl u;
    std::wstring e;
    wchar_t url[64];
    swprintf(url, 64, L"http://127.0.0.1:%u", static_cast<unsigned>(s->puerto));
    CHECK(parse_panel_url(url, &u, &e));
    uint8_t token[KR_DEVICE_TOKEN_SIZE];
    for (size_t i = 0; i < sizeof token; ++i) token[i] = static_cast<uint8_t>(0xA0 + i);
    kr_inventory inv = {"PRUEBA", "windows", "Windows de prueba", "x64", "0.1.0"};
    char peticion[KR_PANEL_MAX_REQUEST];
    size_t n = 0;
    CHECK(kr_panel_build_request(KR_PANEL_ENROLL, u.host_header.c_str(), token, nullptr, &inv, peticion,
                                 sizeof peticion, &n) == KR_OK);
    Cancelador cancelador;
    r = panel_exchange(u, nullptr, peticion, n, &cancelador);
    terminar(s);
    return r;
}

void test_intercambio() {
    Servidor s1;
    const std::string cuerpo = "{\"codigo\": 340654349, \"nuevo\": true, \"intervalo\": 30}";
    Intercambio r = pedir("HTTP/1.1 201 Created\r\nContent-Type: application/json\r\nContent-Length: " +
                              std::to_string(cuerpo.size()) + "\r\n\r\n" + cuerpo,
                          &s1);
    CHECK(r.resultado == Resultado::Ok && r.reply.http_status == 201 && r.reply.code == 340654349u &&
          r.reply.is_new == 1);
    CHECK(s1.recibido.rfind("POST /api/v1/enroll HTTP/1.0\r\n", 0) == 0);
    CHECK(s1.recibido.find("\"nombre_equipo\":\"PRUEBA\"") != std::string::npos);

    Servidor s2;  // 403 sin cuerpo y cierre
    r = pedir("HTTP/1.1 403 Forbidden\r\n\r\n", &s2);
    CHECK(r.resultado == Resultado::Ok && r.reply.http_status == 403);

    Servidor s3;  // cierra sin responder
    r = pedir("", &s3);
    CHECK(r.resultado == Resultado::SinRed);

    Servidor s4;  // responde algo que no es HTTP
    r = pedir("SSH-2.0-OpenSSH\r\n\r\n", &s4);
    CHECK(r.resultado == Resultado::Formato);

    // Puerto cerrado: conexión rechazada, sin esperar el tiempo límite completo.
    Servidor libre;
    iniciar(&libre, "");
    const unsigned short cerrado = libre.puerto;
    closesocket(libre.escucha);
    WaitForSingleObject(libre.hilo, 2000);
    CloseHandle(libre.hilo);
    PanelUrl u;
    std::wstring e;
    wchar_t url[64];
    swprintf(url, 64, L"http://127.0.0.1:%u", static_cast<unsigned>(cerrado));
    CHECK(parse_panel_url(url, &u, &e));
    Cancelador cancelador;
    const DWORD t0 = GetTickCount();
    r = panel_exchange(u, nullptr, "x", 1, &cancelador);
    CHECK(r.resultado == Resultado::SinRed && r.error_sistema == WSAECONNREFUSED);
    CHECK(GetTickCount() - t0 < 9000);
    std::printf("intercambio HTTP: 201, 403, cierre sin respuesta, basura y puerto cerrado\n");
}

}  // namespace

int main(int argc, char** argv) {
    if (argc == 2 && !std::strcmp(argv[1], "--bateria")) {
        test_battery();
        return failures == 0 ? 0 : 1;
    }
    if (argc == 2 && !std::strcmp(argv[1], "--visor")) {
        test_android_keyboard();
        test_viewer_rotation();
        if (!failures) std::printf("OK: teclado, navegación Android, rotación y coordenadas del visor\n");
        return failures == 0 ? 0 : 1;
    }
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return 1;
    test_url();
    test_relay_url();
    testDeviceName();
    test_inventario_detallado();
    test_tramas();
    test_identidad();
    test_battery();
    test_inventario();
    test_intercambio();
    WSACleanup();
    if (failures == 0) std::printf("OK: todas las pruebas de la app\n");
    return failures == 0 ? 0 : 1;
}
