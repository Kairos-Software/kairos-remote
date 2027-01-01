// Pruebas del cliente del panel: armado de peticiones y lectura de respuestas no confiables.
#include "kairos/kairos.h"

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

uint8_t kToken[KR_DEVICE_TOKEN_SIZE];

std::string build(kr_panel_op op, const char* host, const char* key, const kr_inventory* inv, kr_status* st) {
    char out[KR_PANEL_MAX_REQUEST];
    size_t n = 12345;
    *st = kr_panel_build_request(op, host, kToken, key, inv, out, sizeof out, &n);
    if (*st != KR_OK) {
        CHECK(n == 0);
        return std::string();
    }
    return std::string(out, n);
}

std::string body_of(const std::string& req) {
    const size_t p = req.find("\r\n\r\n");
    return p == std::string::npos ? std::string() : req.substr(p + 4);
}

void test_build_enroll() {
    kr_inventory inv = {"PC-Óptica \"Norte\" \\ 1", "windows", "Windows 10.0.19044", "x64", "0.1.0"};
    kr_status st;
    const std::string req = build(KR_PANEL_ENROLL, "kairosremote.grupokairosarg.com", "clave-instalador", &inv, &st);
    CHECK(st == KR_OK);
    CHECK(req.rfind("POST /api/v1/enroll HTTP/1.0\r\n", 0) == 0);
    CHECK(req.find("\r\nHost: kairosremote.grupokairosarg.com\r\n") != std::string::npos);
    CHECK(req.find("\r\nAuthorization: Bearer 000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f\r\n") !=
          std::string::npos);
    CHECK(req.find("\r\nX-Kairos-Alta: clave-instalador\r\n") != std::string::npos);
    CHECK(req.find("\r\nConnection: close\r\n") != std::string::npos);
    CHECK(req.find("\r\nUser-Agent: KairosRemote/") != std::string::npos);
    const std::string body = body_of(req);
    CHECK(body ==
          "{\"nombre_equipo\":\"PC-Óptica \\\"Norte\\\" \\\\ 1\",\"sistema\":\"windows\","
          "\"version_sistema\":\"Windows 10.0.19044\",\"arquitectura\":\"x64\",\"version_kairos\":\"0.1.0\"}");
    char len[32];
    std::snprintf(len, sizeof len, "\r\nContent-Length: %u\r\n", static_cast<unsigned>(body.size()));
    CHECK(req.find(len) != std::string::npos);
    std::printf("alta: petición correcta\n");
}

void test_build_heartbeat_and_empty() {
    kr_status st;
    std::string req = build(KR_PANEL_HEARTBEAT, "127.0.0.1:8770", "clave", nullptr, &st);
    CHECK(st == KR_OK);
    CHECK(req.rfind("POST /api/v1/heartbeat HTTP/1.0\r\n", 0) == 0);
    CHECK(req.find("X-Kairos-Alta") == std::string::npos);  // la clave del instalador solo va en el alta
    CHECK(req.find("\r\nHost: 127.0.0.1:8770\r\n") != std::string::npos);
    CHECK(body_of(req) == "{}");
    kr_inventory vacio = {nullptr, "", nullptr, "", ""};
    req = build(KR_PANEL_ENROLL, "[::1]:8770", nullptr, &vacio, &st);
    CHECK(st == KR_OK && body_of(req) == "{}");
    CHECK(req.find("X-Kairos-Alta") == std::string::npos);
}

void test_build_truncates_by_code_points() {
    std::string largo;
    for (int i = 0; i < 200; ++i) largo += "ñ";  // 2 bytes por carácter
    std::string version(40, 'v');
    kr_inventory inv = {largo.c_str(), nullptr, nullptr, nullptr, version.c_str()};
    kr_status st;
    const std::string body = body_of(build(KR_PANEL_ENROLL, "h", nullptr, &inv, &st));
    CHECK(st == KR_OK);
    std::string esperado = "{\"nombre_equipo\":\"";
    for (int i = 0; i < 128; ++i) esperado += "ñ";
    esperado += "\",\"version_kairos\":\"" + std::string(32, 'v') + "\"}";
    CHECK(body == esperado);
}

void test_build_rejects_invalid() {
    kr_status st;
    const char* malos[] = {
        "con\ttab", "con\nsalto", "con\x7f" "del", "\xC0\x80", "\x80suelto", "\xED\xA0\x80", "\xF4\x90\x80\x80",
        "corto\xE2\x82", "\xFF",
    };
    for (const char* m : malos) {
        kr_inventory inv = {m, nullptr, nullptr, nullptr, nullptr};
        build(KR_PANEL_ENROLL, "h", nullptr, &inv, &st);
        CHECK(st == KR_ERR_ARGUMENT);
    }
    kr_inventory so = {nullptr, "linux", nullptr, nullptr, nullptr};
    build(KR_PANEL_ENROLL, "h", nullptr, &so, &st);
    CHECK(st == KR_ERR_ARGUMENT);
    kr_inventory arq = {nullptr, nullptr, nullptr, "mips", nullptr};
    build(KR_PANEL_ENROLL, "h", nullptr, &arq, &st);
    CHECK(st == KR_ERR_ARGUMENT);
    // Inyección de cabeceras por el host o la clave.
    build(KR_PANEL_ENROLL, "a\r\nX-Malo: 1", nullptr, nullptr, &st);
    CHECK(st == KR_ERR_ARGUMENT);
    build(KR_PANEL_ENROLL, "", nullptr, nullptr, &st);
    CHECK(st == KR_ERR_ARGUMENT);
    build(KR_PANEL_ENROLL, std::string(256, 'a').c_str(), nullptr, nullptr, &st);
    CHECK(st == KR_ERR_ARGUMENT);
    build(KR_PANEL_ENROLL, "h", "con espacio", nullptr, &st);
    CHECK(st == KR_ERR_ARGUMENT);
    build(KR_PANEL_ENROLL, "h", "a\r\nb", nullptr, &st);
    CHECK(st == KR_ERR_ARGUMENT);

    char out[KR_PANEL_MAX_REQUEST];
    size_t n = 7;
    const uint8_t cero[KR_DEVICE_TOKEN_SIZE] = {};
    CHECK(kr_panel_build_request(KR_PANEL_ENROLL, "h", cero, nullptr, nullptr, out, sizeof out, &n) ==
          KR_ERR_ARGUMENT && n == 0);
    CHECK(kr_panel_build_request(static_cast<kr_panel_op>(9), "h", kToken, nullptr, nullptr, out, sizeof out, &n) ==
          KR_ERR_ARGUMENT);
    CHECK(kr_panel_build_request(KR_PANEL_ENROLL, nullptr, kToken, nullptr, nullptr, out, sizeof out, &n) ==
          KR_ERR_ARGUMENT);
    CHECK(kr_panel_build_request(KR_PANEL_ENROLL, "h", nullptr, nullptr, nullptr, out, sizeof out, &n) ==
          KR_ERR_ARGUMENT);
    CHECK(kr_panel_build_request(KR_PANEL_ENROLL, "h", kToken, nullptr, nullptr, out, sizeof out, nullptr) ==
          KR_ERR_ARGUMENT);
    CHECK(kr_panel_build_request(KR_PANEL_ENROLL, "h", kToken, nullptr, nullptr, out, 40, &n) == KR_ERR_BUFFER &&
          n == 0);
    std::printf("entradas inválidas de la petición rechazadas\n");
}

kr_status parse(const std::string& r, int closed, kr_panel_reply* rep) {
    return kr_panel_parse_response(reinterpret_cast<const uint8_t*>(r.data()), r.size(), closed, rep);
}

std::string http(const char* status_line, const std::string& body, bool with_length = true) {
    std::string r = std::string(status_line) + "\r\nContent-Type: application/json\r\n";
    if (with_length) r += "Content-Length: " + std::to_string(body.size()) + "\r\n";
    return r + "\r\n" + body;
}

// Entrada 047: consultar y descargar la última versión de Windows.
void test_update() {
    char buffer[2048];
    size_t n = 0;
    CHECK(kr_panel_build_update_request(0, "kairos.test", kToken, "x64", buffer, sizeof buffer, &n) == KR_OK);
    std::string req(buffer, n);
    CHECK(req.find("POST /api/v1/actualizacion HTTP/1.0\r\n") == 0 && body_of(req) == R"({"arquitectura":"x64"})");
    CHECK(kr_panel_build_update_request(1, "kairos.test", kToken, "x86", buffer, sizeof buffer, &n) == KR_OK);
    req.assign(buffer, n);
    CHECK(req.find("POST /api/v1/actualizacion/descargar HTTP/1.0\r\n") == 0);
    CHECK(kr_panel_build_update_request(0, "kairos.test", kToken, "arm", buffer, sizeof buffer, &n) == KR_ERR_ARGUMENT);
    CHECK(kr_panel_build_update_request(0, "kairos.test", kToken, nullptr, buffer, sizeof buffer, &n) == KR_ERR_ARGUMENT);
    const uint8_t zero[KR_DEVICE_TOKEN_SIZE] = {};
    CHECK(kr_panel_build_update_request(0, "kairos.test", zero, "x64", buffer, sizeof buffer, &n) == KR_ERR_ARGUMENT);

    kr_update_info info{};
    auto run = [&](const std::string& body, const char* status = "HTTP/1.0 200 OK") {
        const auto response = http(status, body);
        return kr_panel_parse_update_info(reinterpret_cast<const uint8_t*>(response.data()), response.size(), 0, &info);
    };
    const std::string hash(64, 'a');
    CHECK(run(R"({"version": "0.5.9", "sha256": ")" + hash + R"(", "tamano": 2298368})") == KR_OK &&
          info.http_status == 200 && !std::strcmp(info.version, "0.5.9") && info.size == 2298368 && info.sha256[63] == 'a');
    CHECK(run(R"({"version":"0.6.0","sha256":")" + hash + R"(","tamano":1,"nuevo":{"x":1}})") == KR_OK);  // campo nuevo
    for (const std::string& bad : std::vector<std::string>{R"({"version":"0.5.9","sha256":")" + hash + R"("})",
                                  R"({"version":"0.5.9;x","sha256":")" + hash + R"(","tamano":1})",
                                  R"({"version":"0.5.9","sha256":")" + std::string(64, 'G') + R"(","tamano":1})",
                                  R"({"version":"0.5.9","sha256":"abc","tamano":1})",
                                  R"({"version":"0.5.9","sha256":")" + hash + R"(","tamano":0})",
                                  R"({"version":"0.5.9","sha256":")" + hash + R"(","tamano":99999999})",
                                  R"({"version":"","sha256":")" + hash + R"(","tamano":1})", std::string("[]")})
        CHECK(run(bad) == KR_ERR_FORMAT && !*info.version);
    CHECK(run(R"({"error":"sin_paquete"})", "HTTP/1.0 404 Not Found") == KR_OK && info.http_status == 404 &&
          !std::strcmp(info.error, "sin_paquete"));
    CHECK(kr_panel_parse_update_info(nullptr, 0, 0, nullptr) == KR_ERR_ARGUMENT);

    // La descarga: el .exe queda entero dentro de la respuesta.
    const std::string file(300000, 'K');
    std::string response = "HTTP/1.0 200 OK\r\nContent-Type: application/octet-stream\r\nContent-Length: " +
                           std::to_string(file.size()) + "\r\n\r\n" + file;
    int status = 0;
    size_t offset = 0, length = 0;
    const auto* bytes = reinterpret_cast<const uint8_t*>(response.data());
    CHECK(kr_panel_parse_update_file(bytes, response.size() - 1, 0, &status, &offset, &length) == KR_NEED_MORE);
    CHECK(kr_panel_parse_update_file(bytes, response.size() - 1, 1, &status, &offset, &length) == KR_ERR_FORMAT);
    CHECK(kr_panel_parse_update_file(bytes, response.size(), 0, &status, &offset, &length) == KR_OK && status == 200 &&
          length == file.size() && response.compare(offset, length, file) == 0);
    std::string big = "HTTP/1.0 200 OK\r\nContent-Length: 99999999\r\n\r\n";  // más de 12 MB: rechazado
    CHECK(kr_panel_parse_update_file(reinterpret_cast<const uint8_t*>(big.data()), big.size(), 0, &status, &offset,
                                     &length) == KR_ERR_FORMAT);
    CHECK(kr_panel_parse_update_file(bytes, response.size(), 0, nullptr, &offset, &length) == KR_ERR_ARGUMENT);
    std::printf("actualización: pedidos, versión y descarga\n");
}

void test_access_password() {
    char out[KR_PANEL_MAX_REQUEST]{};
    size_t n = 0;
    auto buildAccess = [&](const char* value) {
        return kr_panel_build_access_password_request("panel.test", kToken, value, out, sizeof out, &n);
    };
    CHECK(buildAccess("prueba-ñ\"\\") == KR_OK);
    const std::string wire(out, n);
    CHECK(wire.find("POST /api/v1/equipo/clave-acceso HTTP/1.0\r\nHost: panel.test\r\n") == 0);
    CHECK(wire.find("\r\nAuthorization: Bearer 000102030405060708090a0b0c0d0e0f101112131415161718191a1b1c1d1e1f\r\n") != wire.npos);
    const std::string escaped = R"({"clave":"prueba-ñ\"\\"})";
    CHECK(body_of(wire) == escaped);
    CHECK(buildAccess("") == KR_OK && body_of(std::string(out, n)) == R"({"clave":""})");
    const auto limit = std::string(126, 'a') + "ñ";
    CHECK(buildAccess(limit.c_str()) == KR_OK && body_of(std::string(out, n)) == "{\"clave\":\"" + limit + "\"}");
    for (const char* invalid : {"a\nb", "\x7f", "\xc0\xaf", "\xf0\x9f", "\xed\xa0\x80"})
        CHECK(buildAccess(invalid) == KR_ERR_ARGUMENT && n == 0);
    CHECK(buildAccess((limit + "a").c_str()) == KR_ERR_ARGUMENT && n == 0);
    CHECK(buildAccess(nullptr) == KR_ERR_ARGUMENT && n == 0);
    const uint8_t zero[KR_DEVICE_TOKEN_SIZE]{};
    CHECK(kr_panel_build_access_password_request("h", zero, "", out, sizeof out, &n) == KR_ERR_ARGUMENT);
    CHECK(kr_panel_build_access_password_request("h\r\n", kToken, "", out, sizeof out, &n) == KR_ERR_ARGUMENT);
    CHECK(kr_panel_build_access_password_request("h", kToken, "", out, 1, &n) == KR_ERR_BUFFER && n == 0);
}

void test_account() {
    kr_panel_reply r{};
    auto run = [&](const std::string& body) { return parse(http("HTTP/1.0 200 OK", body), 0, &r); };
    const char* escapedName = R"({"codigo":123456789,"cuenta":"lucía","nombre":"Luc\u00eda \ud83d\ude00"})";
    CHECK(run(R"({"codigo":"123456789","cuenta":"ana"})") == KR_OK && r.code == 123456789);
    CHECK(run(R"({"codigo":"12345678x","cuenta":"ana"})") == KR_ERR_FORMAT);
    CHECK(run(escapedName) == KR_OK);
    CHECK(!std::strcmp(r.account, "lucía") && !std::strcmp(r.name, "Lucía 😀"));
    CHECK(run(R"({"codigo":123456789})") == KR_OK && !*r.name && !*r.account);
    for (const char* field : {R"("cuenta":null)", R"("nombre":"\ud800")", R"("cuenta":"a","cuenta":"b")",
                              R"("nombre":"\u0000")", R"("nombre":3)", "\"cuenta\":\"\xff\""}) {
        CHECK(run(std::string("{\"codigo\":123456789,") + field + "}") == KR_ERR_FORMAT);
        CHECK(!*r.name && !*r.account);
    }
    CHECK(run("{\"codigo\":123456789,\"cuenta\":\"" + std::string(151, 'x') + "\"}") == KR_ERR_FORMAT);
    char out[4096];
    size_t n;
    auto build_account = [&](const char* user, const char* pass) {
        return kr_panel_build_account_request("local", kToken, user, pass, out, sizeof out, &n);
    };
    CHECK(build_account("josé", "prueba\"😀") == KR_OK);
    const std::string req(out, n);
    CHECK(req.find("POST /api/v1/vincular HTTP/1.0") == 0 && req.find("Authorization: Bearer ") != std::string::npos);
    const char* expectedBody = R"({"usuario":"josé","clave":"prueba\"😀"})";
    CHECK(body_of(req) == expectedBody);
    CHECK(build_account(nullptr, nullptr) == KR_OK && std::string(out, n).find("POST /api/v1/desvincular ") == 0);
    CHECK(build_account(nullptr, "x") == KR_ERR_ARGUMENT && !n);
    CHECK(build_account("x", std::string(129, 'x').c_str()) == KR_ERR_ARGUMENT && !n);
    CHECK(build_account("x", "") == KR_ERR_ARGUMENT && !n);
}

void test_devices() {
    char buffer[2048];
    size_t n = 0;
    auto buildDevice = [&](kr_device_op op, uint32_t code, const char* key = nullptr) {
        return kr_panel_build_device_request(op, "local", kToken, code, key, buffer, sizeof buffer, &n);
    };
    CHECK(buildDevice(KR_DEVICE_LIST, 0) == KR_OK);
    std::string req(buffer, n);
    CHECK(req.find("POST /api/v1/equipos HTTP/1.0\r\n") == 0 && body_of(req) == R"({"version":2,"todos":false})");  // entradas 044 y 045
    CHECK(req.find("Authorization: Bearer 00010203040506070809") != std::string::npos);
    CHECK(buildDevice(KR_DEVICE_VIEW, 123456789) == KR_OK);
    CHECK(std::string(buffer, n).find("POST /api/v1/equipos/clave HTTP/1.0") == 0);
    CHECK(body_of(std::string(buffer, n)) == R"({"codigo":123456789,"accion":"ver"})");
    CHECK(buildDevice(KR_DEVICE_SAVE, 123456789, "prueba\"\\ñ") == KR_OK);
    const char* escaped = R"({"codigo":123456789,"accion":"guardar","clave":"prueba\"\\ñ"})";
    CHECK(body_of(std::string(buffer, n)) == escaped);
    CHECK(buildDevice(KR_DEVICE_SAVE, 123456789, "") == KR_OK);
    CHECK(body_of(std::string(buffer, n)) == R"({"codigo":123456789,"accion":"guardar","clave":""})");
    CHECK(buildDevice(KR_DEVICE_SAVE, 123456789, std::string(128, 'z').c_str()) == KR_OK);
    CHECK(buildDevice(KR_DEVICE_SAVE, 123456789, std::string(129, 'z').c_str()) == KR_ERR_ARGUMENT && !n);
    for (auto key : {"\xFF", "a\nb", "\xC0\x80", "\xed\xa0\x80"})
        CHECK(buildDevice(KR_DEVICE_SAVE, 123456789, key) == KR_ERR_ARGUMENT && !n);
    CHECK(buildDevice(KR_DEVICE_VIEW, 1000000000) == KR_ERR_ARGUMENT);
    CHECK(buildDevice(KR_DEVICE_VIEW, 99999999) == KR_ERR_ARGUMENT);
    CHECK(buildDevice(KR_DEVICE_VIEW, 123456789, "") == KR_ERR_ARGUMENT);
    CHECK(buildDevice(KR_DEVICE_SAVE, 123456789) == KR_ERR_ARGUMENT);
    CHECK(buildDevice(KR_DEVICE_LIST, 123456789) == KR_ERR_ARGUMENT);
    CHECK(buildDevice(static_cast<kr_device_op>(9), 0) == KR_ERR_ARGUMENT);
    CHECK(kr_panel_build_device_request(KR_DEVICE_LIST, "h\n", kToken, 0, nullptr, buffer, sizeof buffer, &n) == KR_ERR_ARGUMENT);
    CHECK(kr_panel_build_device_request(KR_DEVICE_LIST, "h", kToken, 0, nullptr, buffer, 1, &n) == KR_ERR_BUFFER && !n);

    std::vector<kr_panel_device> list(KR_PANEL_MAX_DEVICES);
    kr_device_reply reply{};
    auto run = [&](kr_device_op op, const std::string& body, const char* status = "HTTP/1.0 200 OK") {
        const auto response = http(status, body);
        return kr_panel_parse_device_response(op, reinterpret_cast<const uint8_t*>(response.data()),
            response.size(), 0, list.data(), list.size(), &reply);
    };
    const std::string row = R"({"codigo":960833734,"nombre":"PC","alias":"Luc\u00eda","sistema":"windows",)"
        R"("version_sistema":"10","cliente":"Norte","en_linea":true,"en_linea_segundos":12345,)"
        R"("ultima_senal_segundos":null,"bateria":87,"cargando":true,"tiene_clave":false,"version_kairos":"0.5.0"})";
    auto wrap = [](const std::string& rows) { return "{\"equipos\":[" + rows + "]}"; };
    CHECK(run(KR_DEVICE_LIST, wrap("")) == KR_OK && !reply.count);
    // Entrada 043: respuesta real de Django (JsonResponse, con espacios y escapes Unicode), no armada a mano.
    const std::string django = R"json({"equipos": [{"codigo": 395240438, "nombre": "CLAUDIOA-PC", "alias": "", "sistema": "windows", "version_sistema": "Windows 10 (10.0.19044)", "cliente": "", "en_linea": true, "en_linea_segundos": 344, "ultima_senal_segundos": 13, "bateria": null, "cargando": null, "tiene_clave": false, "version_kairos": "0.5.1"}, {"codigo": 653399766, "nombre": "PRUEBA-\u00d1AND\u00da", "alias": "", "sistema": "windows", "version_sistema": "Windows 10 (10.0.19044)", "cliente": "", "en_linea": true, "en_linea_segundos": 0, "ultima_senal_segundos": 0, "bateria": null, "cargando": null, "tiene_clave": false, "version_kairos": "0.5.1"}, {"codigo": 763065417, "nombre": "CLAUDIOA-PC", "alias": "", "sistema": "windows", "version_sistema": "Windows 10 (10.0.19044)", "cliente": "", "en_linea": false, "en_linea_segundos": null, "ultima_senal_segundos": 2165, "bateria": 63, "cargando": true, "tiene_clave": false, "version_kairos": "0.1.0"}, {"codigo": 818192930, "nombre": "CLAUDIOA-PC", "alias": "", "sistema": "windows", "version_sistema": "Windows 10 (10.0.19044)", "cliente": "", "en_linea": false, "en_linea_segundos": null, "ultima_senal_segundos": 78109, "bateria": null, "cargando": null, "tiene_clave": false, "version_kairos": "0.1.0"}]})json";
    CHECK(run(KR_DEVICE_LIST, django) == KR_OK && reply.count == 4);
    CHECK(!std::strcmp(list[1].name, "PRUEBA-ÑANDÚ") && list[1].battery == -1 && list[1].charging == -1);
    CHECK(run(KR_DEVICE_LIST, wrap(row)) == KR_OK && reply.count == 1 && reply.http_status == 200);
    const auto& d = list.front();
    CHECK(d.code == 960833734 && !std::strcmp(d.alias, "Lucía") && d.battery == 87 && d.charging == 1);
    CHECK(d.online && !d.has_password && d.online_seconds == 12345 && d.last_seen_seconds == -1);
    auto replace = [&](std::string from, std::string to) {
        auto value = row;
        return value.replace(value.find(from), from.size(), to);
    };
    CHECK(run(KR_DEVICE_LIST, wrap(replace("12345", "null"))) == KR_OK && d.online_seconds == -1);
    CHECK(run(KR_DEVICE_LIST, wrap(replace("87", "0"))) == KR_OK && d.battery == 0);
    CHECK(run(KR_DEVICE_LIST, wrap(replace("87", "100"))) == KR_OK && d.battery == 100);
    CHECK(run(KR_DEVICE_LIST, wrap(replace("87,\"cargando\":true", "null,\"cargando\":null"))) == KR_OK &&
          d.battery == -1 && d.charging == -1);
    for (auto code : {"-123456789", "12345678", "1000000000", "012345678", "null", "\"123456789\"", "1e8"})
        CHECK(run(KR_DEVICE_LIST, wrap(replace("960833734", code))) == KR_ERR_FORMAT);
    for (auto seconds : {"-1", "9223372036854775808", "18446744073709551616", "1.2", "\"0\"", "true", "01"})
        CHECK(run(KR_DEVICE_LIST, wrap(replace("12345", seconds))) == KR_ERR_FORMAT);
    for (auto percent : {"-1", "101", "1e1", "0.5", "\"1\"", "false", "{}"})
        CHECK(run(KR_DEVICE_LIST, wrap(replace("87", percent))) == KR_ERR_FORMAT);
    for (auto text : {"\\u0000", "\\n", "\xff", "\\ud800", "\\udc00", "\\q", "\xc0\x80"})
        CHECK(run(KR_DEVICE_LIST, wrap(replace("PC", text))) == KR_ERR_FORMAT);
    CHECK(run(KR_DEVICE_LIST, wrap(replace("PC", std::string(148, 'a') + "ñ"))) == KR_OK);
    CHECK(run(KR_DEVICE_LIST, wrap(replace("PC", std::string(149, 'a') + "ñ"))) == KR_ERR_FORMAT);
    for (const auto& bad : {replace("true", "null"), replace("false", "0"), replace("null", "-1"),
            replace("\"PC\"", "null"), replace("\"cargando\":true", "\"cargando\":1"),
            replace("\"alias\"", "\"nombre\""), replace("\"bateria\":87,", ""), replace("}", ",}"),
            replace("\"cargando\":true", "\"cargando\":true,\"vinculado\":1"), row + ",", row + "x", std::string("{}")})
        CHECK(run(KR_DEVICE_LIST, wrap(bad)) == KR_ERR_FORMAT && !reply.count);
    // Entrada 044: versión 2, campos «vinculado» y «cuenta», y un campo desconocido que se saltea.
    CHECK(run(KR_DEVICE_LIST, wrap(replace("}", ",\"otro\":{\"a\":[1,2]},\"vinculado\":true,\"cuenta\":\"ana\"}"))) ==
              KR_OK && reply.count == 1 && list[0].linked == 1 && !std::strcmp(list[0].account, "ana"));
    CHECK(run(KR_DEVICE_LIST, wrap(row)) == KR_OK && list[0].linked == -1 && !*list[0].account);
    CHECK(run(KR_DEVICE_LIST, "{\"version\": 2, \"equipos\": [" + row + "]}") == KR_OK && reply.count == 1);
    for (const std::string bad : {"{\"version\":1,\"equipos\":[]}", "{\"version\":2}", "{\"equipos\":[],\"equipos\":[]}",
                                  "{\"version\":\"2\",\"equipos\":[]}", "{\"equipos\":[],\"x\":1}"})
        CHECK(run(KR_DEVICE_LIST, bad) == KR_ERR_FORMAT);
    CHECK(buildDevice(KR_DEVICE_LINK, 123456789) == KR_OK);
    std::string link(buffer, n);
    CHECK(link.find("POST /api/v1/equipos/vincular HTTP/1.0\r\n") == 0 &&
          body_of(link) == R"({"codigo":123456789,"vincular":true})");
    CHECK(buildDevice(KR_DEVICE_UNLINK, 123456789) == KR_OK);
    link.assign(buffer, n);
    CHECK(body_of(link) == R"({"codigo":123456789,"vincular":false})");
    CHECK(buildDevice(KR_DEVICE_LINK, 0) == KR_ERR_ARGUMENT && buildDevice(KR_DEVICE_LINK, 123456789, "x") == KR_ERR_ARGUMENT);
    CHECK(run(KR_DEVICE_LINK, R"({"codigo": 123456789, "vinculado": true})") == KR_OK && reply.linked == 1);
    CHECK(run(KR_DEVICE_UNLINK, R"({"codigo":123456789,"vinculado":false})") == KR_OK && reply.linked == 0);
    for (const std::string bad : {R"({"codigo":123456789,"vinculado":false})", R"({"codigo":123456789})",
                                  R"({"vinculado":true})", R"({"codigo":12,"vinculado":true})",
                                  R"({"codigo":123456789,"vinculado":true,"x":1})"})
        CHECK(run(KR_DEVICE_LINK, bad) == KR_ERR_FORMAT);
    CHECK(run(KR_DEVICE_LINK, R"({"error":"sin_permiso"})", "HTTP/1.0 403 Forbidden") == KR_OK &&
          reply.http_status == 403 && !std::strcmp(reply.error, "sin_permiso"));
    std::string batch;
    for (unsigned i = 0; i < KR_PANEL_MAX_DEVICES; ++i)
        batch += (i ? "," : "") + replace("960833734", std::to_string(100000000 + i));
    CHECK(run(KR_DEVICE_LIST, wrap(batch)) == KR_OK && reply.count == 500);
    CHECK(run(KR_DEVICE_LIST, wrap(batch + "," + row)) == KR_ERR_FORMAT && !reply.count);
    CHECK(run(KR_DEVICE_SAVE, "{}") == KR_OK);
    CHECK(run(KR_DEVICE_SAVE, R"({"clave":"x"})") == KR_ERR_FORMAT);
    const char* escapedPassword = R"({"clave":"prueba\\\"\ud83d\ude00"})";
    CHECK(run(KR_DEVICE_VIEW, escapedPassword) == KR_OK);
    CHECK(!std::strcmp(reply.password, "prueba\\\"😀"));
    for (auto bad : {"{}", "[]", "{\"clave\":null}", "{\"clave\":0}", "{\"clave\":\"\\u0000\"}",
                     "{\"clave\":\"x\",\"clave\":\"y\"}", "{\"clave\":\"x\"}x", "{\"clave\":\"\xff\"}"})
        CHECK(run(KR_DEVICE_VIEW, bad) == KR_ERR_FORMAT && !*reply.password);
    CHECK(run(KR_DEVICE_VIEW, "{\"clave\":\"" + std::string(129, 'x') + "\"}") == KR_ERR_FORMAT);
    CHECK(run(KR_DEVICE_VIEW, R"({"error":"sin_permiso"})", "HTTP/1.1 403 Forbidden") == KR_OK &&
          reply.http_status == 403 && !std::strcmp(reply.error, "sin_permiso"));
    CHECK(run(KR_DEVICE_LIST, R"({"error":"sin_cuenta"})", "HTTP/1.1 403 Forbidden") == KR_OK);
    CHECK(run(KR_DEVICE_VIEW, R"({"error":"equipo_desconocido"})", "HTTP/1.1 404 Not Found") == KR_OK);
    CHECK(run(KR_DEVICE_LIST, "{}", "HTTP/1.1 403 Forbidden") == KR_ERR_FORMAT);
    CHECK(run(KR_DEVICE_LIST, R"({"error":"token"})", "HTTP/1.0 401 Unauthorized") == KR_OK && reply.http_status == 401);
    CHECK(run(KR_DEVICE_LIST, R"({"error":"limite"})", "HTTP/1.0 429 Too Many Requests") == KR_OK && reply.http_status == 429);
    CHECK(run(KR_DEVICE_LIST, R"({"equipos":null})") == KR_ERR_FORMAT);
    CHECK(run(KR_DEVICE_LIST, R"({"equipos":[],"equipos":[]})") == KR_ERR_FORMAT);
    CHECK(run(KR_DEVICE_VIEW, R"({"clave":""})") == KR_OK && !*reply.password);
    CHECK(run(KR_DEVICE_VIEW, "{\"clave\":\"" + std::string(128, 'a') + "\"}") == KR_OK);
    CHECK(run(KR_DEVICE_LIST, wrap(replace("12345", "9223372036854775807"))) == KR_OK &&
          d.online_seconds == INT64_MAX);
    const auto response = http("HTTP/1.1 200 OK", wrap(row));
    auto bytes = reinterpret_cast<const uint8_t*>(response.data());
    CHECK(kr_panel_parse_device_response(KR_DEVICE_LIST, bytes, response.size() - 1, 1, list.data(), list.size(),
                                          &reply) == KR_ERR_FORMAT);
    CHECK(kr_panel_parse_device_response(KR_DEVICE_LIST, bytes, KR_PANEL_MAX_DEVICE_RESPONSE + 1, 0,
                                          list.data(), list.size(), &reply) == KR_ERR_FORMAT);
    for (size_t i = 0; i < response.size(); ++i)
        CHECK(kr_panel_parse_device_response(KR_DEVICE_LIST, bytes, i, 0, list.data(), list.size(), &reply) == KR_NEED_MORE);
    CHECK(kr_panel_parse_device_response(KR_DEVICE_LIST, bytes, response.size(), 0, list.data(), 0, &reply) == KR_ERR_FORMAT);
    CHECK(kr_panel_parse_device_response(KR_DEVICE_LIST, bytes, response.size(), 0, nullptr, 0, &reply) == KR_ERR_ARGUMENT);
    CHECK(kr_panel_parse_device_response(KR_DEVICE_VIEW, nullptr, 2, 1, nullptr, 0, &reply) == KR_ERR_ARGUMENT);
    std::printf("Mis equipos: pedidos, claves de prueba, errores y límite de 500 equipos\n");
}

void test_battery() {
    kr_inventory inventory{};
    kr_status status;
    auto send = [&]() { return body_of(build(KR_PANEL_HEARTBEAT, "h", nullptr, &inventory, &status)); };
    CHECK(send() == R"({"bateria":null,"cargando":null})");
    inventory.has_battery = 1;
    CHECK(send() == R"({"bateria":0,"cargando":false})");
    inventory.battery = 100;
    inventory.charging = 1;
    CHECK(send() == R"({"bateria":100,"cargando":true})");
    inventory.charging = 2;
    CHECK(send().empty() && status == KR_ERR_ARGUMENT);
    inventory.charging = 0;
    for (int n : {-1, 101, 255}) {
        inventory.battery = n;
        CHECK(send().empty() && status == KR_ERR_ARGUMENT);
    }
}

void test_parse_ok() {
    kr_panel_reply rep;
    const std::string r = http("HTTP/1.1 201 Created", "{\"codigo\": 140256574, \"nuevo\": true, \"intervalo\": 30}");
    CHECK(parse(r, 0, &rep) == KR_OK);
    CHECK(rep.http_status == 201 && rep.code == 140256574u && rep.is_new == 1 && rep.interval == 30);

    // Cada prefijo incompleto pide más bytes, sin leer fuera del búfer.
    for (size_t i = 0; i < r.size(); ++i) {
        CHECK(kr_panel_parse_response(reinterpret_cast<const uint8_t*>(r.data()), i, 0, &rep) == KR_NEED_MORE);
    }
    // Con el cierre del servidor, un prefijo incompleto es un error.
    CHECK(kr_panel_parse_response(reinterpret_cast<const uint8_t*>(r.data()), r.size() - 1, 1, &rep) ==
          KR_ERR_FORMAT);

    // Sin Content-Length, el cuerpo termina con el cierre.
    const std::string s = http("HTTP/1.0 200 OK", "{\"intervalo\":45,\"codigo\":999999999}", false);
    CHECK(parse(s, 0, &rep) == KR_NEED_MORE);
    CHECK(parse(s, 1, &rep) == KR_OK && rep.http_status == 200 && rep.code == 999999999u && rep.interval == 45 &&
          rep.is_new == 0);

    // Campos desconocidos (con anidamiento) se ignoran; el intervalo se acota.
    CHECK(parse(http("HTTP/1.1 200 OK",
                     " {\"otro\":{\"a\":[1,2.5e3,-4,\"x\\u00e9\\\"\",null,{}]},\"codigo\":100000000,\"intervalo\":1} "),
                0, &rep) == KR_OK);
    CHECK(rep.code == 100000000u && rep.interval == KR_PANEL_MIN_INTERVAL);
    CHECK(parse(http("HTTP/1.1 200 OK", "{\"codigo\":123456789,\"intervalo\":99999,\"nuevo\":false}"), 0, &rep) ==
          KR_OK);
    CHECK(rep.interval == KR_PANEL_MAX_INTERVAL && rep.is_new == 0);
    // Bytes de más después del cuerpo declarado no se leen.
    CHECK(parse(http("HTTP/1.1 200 OK", "{\"codigo\":123456789}") + "basura", 0, &rep) == KR_OK);
    std::printf("respuestas correctas leídas\n");
}

void test_parse_errors_status() {
    kr_panel_reply rep;
    CHECK(parse(http("HTTP/1.1 403 Forbidden", "{\"error\":\"equipo dado de baja\"}"), 0, &rep) == KR_OK);
    CHECK(rep.http_status == 403 && rep.code == 0);
    CHECK(parse(http("HTTP/1.1 429 Too Many Requests", "<html>no JSON</html>"), 0, &rep) == KR_OK);
    CHECK(rep.http_status == 429);
    CHECK(parse("HTTP/1.1 503 Service Unavailable\r\n\r\n", 1, &rep) == KR_OK && rep.http_status == 503);
}

void test_parse_rejects_malformed() {
    kr_panel_reply rep;
    const std::string malas[] = {
        http("HTTP/2 200 OK", "{\"codigo\":123456789}"),
        http("HTTP/1.1 2OO OK", "{\"codigo\":123456789}"),
        http("HTTX/1.1 200 OK", "{\"codigo\":123456789}"),
        http("HTTP/1.1 099 Raro", "{}"),
        http("HTTP/1.1 200 OK", "{}"),                                      // falta el código
        http("HTTP/1.1 200 OK", "{\"codigo\":99999999}"),                   // 8 cifras
        http("HTTP/1.1 200 OK", "{\"codigo\":1000000000}"),                 // 10 cifras
        http("HTTP/1.1 200 OK", "{\"codigo\":\"123456789\"}"),              // texto
        http("HTTP/1.1 200 OK", "{\"codigo\":123456789.0}"),
        http("HTTP/1.1 200 OK", "{\"codigo\":-123456789}"),
        http("HTTP/1.1 200 OK", "{\"codigo\":0123456789}"),
        http("HTTP/1.1 200 OK", "{\"codigo\":123456789,\"codigo\":987654321}"),  // repetida
        http("HTTP/1.1 200 OK", "{\"codigo\":123456789} x"),
        http("HTTP/1.1 200 OK", "{\"codigo\":123456789,}"),
        http("HTTP/1.1 200 OK", "{\"codigo\":123456789,\"nuevo\":1}"),
        http("HTTP/1.1 200 OK", "[123456789]"),
        http("HTTP/1.1 200 OK", "{\"codigo\":123456789,\"a\":\"sin cierre}"),
        http("HTTP/1.1 200 OK", "{\"codigo\":123456789,\"a\":\"\\q\"}"),
        http("HTTP/1.1 200 OK", "{\"codigo\":123456789,\"a\":tru}"),
        http("HTTP/1.1 200 OK", "{\"codigo\":123456789,\"intervalo\":-5}"),
        "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n10\r\n{\"codigo\":1}\r\n0\r\n\r\n",
        "HTTP/1.1 200 OK\r\nContent-Length: 1x\r\n\r\n{}",
        "HTTP/1.1 200 OK\r\nContent-Length: 99999999\r\n\r\n{}",
        "HTTP/1.1 200 OK\r\nContent-Length: 2\r\nContent-Length: 3\r\n\r\n{}",
        "HTTP/1.1 200 OK\r\nCabecera sin dos puntos\r\n\r\n{}",
    };
    for (const auto& m : malas) {
        const kr_status st = parse(m, 1, &rep);
        CHECK(st == KR_ERR_FORMAT);
        if (st != KR_ERR_FORMAT) std::printf("  aceptada: %s\n", m.c_str());
        CHECK(rep.code == 0);
    }
    // Anidamiento excesivo.
    std::string bomba = "{\"x\":";
    for (int i = 0; i < 200; ++i) bomba += "[";
    for (int i = 0; i < 200; ++i) bomba += "]";
    bomba += ",\"codigo\":123456789}";
    CHECK(parse(http("HTTP/1.1 200 OK", bomba), 0, &rep) == KR_ERR_FORMAT);
    // Cabeceras interminables y respuestas demasiado grandes.
    CHECK(parse("HTTP/1.1 200 OK\r\nX: " + std::string(9000, 'a'), 0, &rep) == KR_ERR_FORMAT);
    std::string enorme(KR_PANEL_MAX_RESPONSE + 1, ' ');
    CHECK(parse(enorme, 0, &rep) == KR_ERR_FORMAT);
    CHECK(kr_panel_parse_response(nullptr, 0, 0, &rep) == KR_NEED_MORE);
    CHECK(kr_panel_parse_response(nullptr, 3, 0, &rep) == KR_ERR_ARGUMENT);
    CHECK(kr_panel_parse_response(reinterpret_cast<const uint8_t*>("x"), 1, 0, nullptr) == KR_ERR_ARGUMENT);
    std::printf("respuestas mal formadas rechazadas\n");
}

void test_parse_random_garbage() {
    // Bytes al azar, con y sin prefijo válido: nunca debe fallar fuera de los códigos previstos.
    uint8_t buf[600];
    kr_panel_reply rep;
    const char prefijo[] = "HTTP/1.1 200 OK\r\nContent-Length: 500\r\n\r\n{\"codigo\":";
    for (int i = 0; i < 2000; ++i) {
        CHECK(kr_random_bytes(buf, sizeof buf) == KR_OK);
        size_t n = 1 + buf[0] % sizeof buf;
        if (i % 2 == 0) std::memcpy(buf, prefijo, sizeof prefijo - 1);
        const kr_status st = kr_panel_parse_response(buf, n, i % 3 == 0, &rep);
        CHECK(st == KR_OK || st == KR_NEED_MORE || st == KR_ERR_FORMAT);
        if (st == KR_OK && rep.http_status >= 200 && rep.http_status <= 299) {
            CHECK(rep.code >= 100000000u && rep.code <= 999999999u);
        }
    }
}

void test_random() {
    uint8_t a[32] = {}, b[32] = {};
    CHECK(kr_random_bytes(a, sizeof a) == KR_OK);
    CHECK(kr_random_bytes(b, sizeof b) == KR_OK);
    CHECK(std::memcmp(a, b, sizeof a) != 0);
    CHECK(kr_random_bytes(nullptr, 4) == KR_ERR_ARGUMENT);
    CHECK(kr_random_bytes(a, 0) == KR_ERR_ARGUMENT);
}

}  // namespace

#include "../../app_windows/src/destination.h"

int main() {
    CHECK(checkDestination(L"", 0) == Destination::invalid);
    CHECK(checkDestination(L"012345678", 0) == Destination::invalid);
    CHECK(checkDestination(L"12345678X", 0) == Destination::invalid);
    CHECK(checkDestination(L"123456789", 123456789) == Destination::self);
    CHECK(checkDestination(L"123456789", 987654321) == Destination::candidate);
    for (size_t i = 0; i < KR_DEVICE_TOKEN_SIZE; ++i) kToken[i] = static_cast<uint8_t>(i);
    test_build_enroll();
    kr_inventory hardware = {};
    char request[KR_PANEL_MAX_REQUEST];
    size_t count = 0;
    CHECK(kr_panel_build_inventory_request(KR_PANEL_ENROLL,"h",kToken,nullptr,&hardware,"CPU","8192 MiB",
          request,sizeof request,&count)==KR_OK);
    CHECK(std::string(request,count).find("8192 MiB")!=std::string::npos);
    CHECK(kr_panel_build_inventory_request(KR_PANEL_ENROLL,"h",kToken,nullptr,&hardware,"bad\n","",
          request,sizeof request,&count)==KR_ERR_ARGUMENT);
    {
        // Hardware detallado (entrada 032): JSON anidado, límites y validaciones.
        const kr_partition parts[] = {{"C:", "Sistema \"principal\"", "NTFS", 256000000000ull, 100000000000ull},
                                      {"D:", "", "FAT32", 1000, 0}};
        const kr_disk disks[] = {{"Samsung SSD 870 EVO", "SATA", 256060514304ull, parts, 2}, {"", "", 0, nullptr, 0}};
        const char* users[] = {"Caja", "Administrador"};
        kr_hardware hw = {"Dell Inc.", "OptiPlex 3080", "Intel Core i5", "8192 MiB", disks, 2, users, 2, "Caja"};
        kr_inventory inv = {"CAJA-01", "windows", "Windows 10", "x64", "0.1.0"};
        CHECK(kr_panel_build_hardware_request(KR_PANEL_HEARTBEAT, "h", kToken, nullptr, &inv, &hw, request,
                                              sizeof request, &count) == KR_OK);
        const std::string r(request, count);
        const std::string cuerpo = r.substr(r.find("\r\n\r\n") + 4);
        CHECK(cuerpo.find("\"fabricante\":\"Dell Inc.\"") != std::string::npos);
        CHECK(cuerpo.find("\"usuarios\":[\"Caja\",\"Administrador\"]") != std::string::npos);
        CHECK(cuerpo.find("\"usuario_actual\":\"Caja\"") != std::string::npos);
        CHECK(cuerpo.find("\"discos\":[{\"modelo\":\"Samsung SSD 870 EVO\",\"bus\":\"SATA\",\"capacidad\":256060514304,"
                          "\"particiones\":[{\"unidad\":\"C:\",\"etiqueta\":\"Sistema \\\"principal\\\"\",\"sistema_archivos\":\"NTFS\","
                          "\"total\":256000000000,\"libre\":100000000000},{\"unidad\":\"D:\",\"sistema_archivos\":\"FAT32\","
                          "\"total\":1000,\"libre\":0}]},{\"capacidad\":0,\"particiones\":[]}]") != std::string::npos);
        CHECK(cuerpo.front() == '{' && cuerpo.back() == '}');
        // Sin inventario: el JSON sigue siendo válido (sin coma inicial).
        kr_hardware solo = {};
        solo.users = users;
        solo.user_count = 1;
        CHECK(kr_panel_build_hardware_request(KR_PANEL_HEARTBEAT, "h", kToken, nullptr, nullptr, &solo, request,
                                              sizeof request, &count) == KR_OK);
        CHECK(std::string(request, count).find("\r\n\r\n{\"usuarios\":[\"Caja\"]}") != std::string::npos);
        // Entrada 054: serie, parte, Office e inicio automático (0 = no se informa).
        kr_hardware extra = {};
        extra.autostart = 2;
        CHECK(kr_panel_build_hardware_request(KR_PANEL_HEARTBEAT, "h", kToken, nullptr, nullptr, &extra, request,
                                              sizeof request, &count) == KR_OK);
        CHECK(std::string(request, count).find("\r\n\r\n{\"inicio_automatico\":true}") != std::string::npos);
        extra = hw;
        extra.serial_number = "5CD1234XYZ";
        extra.part_number = "2UX61LA#ABM";
        extra.office = "Microsoft Office Hogar y Empresas 2019 - es-es (16.0.10827.20181)";
        extra.autostart = 1;
        extra.access_configured = 2;  // 056
        CHECK(kr_panel_build_hardware_request(KR_PANEL_HEARTBEAT, "h", kToken, nullptr, &inv, &extra, request,
                                              sizeof request, &count) == KR_OK);
        CHECK(std::string(request, count).find("\"acceso_configurado\":true") != std::string::npos);
        extra.access_configured = 0;
        const std::string con_extra(request, count);
        CHECK(con_extra.find("\"numero_serie\":\"5CD1234XYZ\",\"numero_parte\":\"2UX61LA#ABM\",\"office\":\"Microsoft Office "
                             "Hogar y Empresas 2019 - es-es (16.0.10827.20181)\"") != std::string::npos && con_extra.find("\"inicio_automatico\":false") !=
              std::string::npos);
        CHECK(cuerpo.find("inicio_automatico") == std::string::npos);  // sin informar, como las apps anteriores
        extra.autostart = 3;
        CHECK(kr_panel_build_hardware_request(KR_PANEL_HEARTBEAT, "h", kToken, nullptr, &inv, &extra, request,
                                              sizeof request, &count) == KR_ERR_ARGUMENT);
        extra.autostart = 2;
        extra.office = "Office\x01";
        CHECK(kr_panel_build_hardware_request(KR_PANEL_HEARTBEAT, "h", kToken, nullptr, &inv, &extra, request,
                                              sizeof request, &count) == KR_ERR_ARGUMENT);
        // Inválidos.
        kr_hardware malo = hw;
        malo.disk_count = KR_PANEL_MAX_DISKS + 1;
        CHECK(kr_panel_build_hardware_request(KR_PANEL_ENROLL, "h", kToken, nullptr, &inv, &malo, request, sizeof request,
                                              &count) == KR_ERR_ARGUMENT);
        malo = hw;
        malo.user_count = 3;
        malo.users = nullptr;
        CHECK(kr_panel_build_hardware_request(KR_PANEL_ENROLL, "h", kToken, nullptr, &inv, &malo, request, sizeof request,
                                              &count) == KR_ERR_ARGUMENT);
        const char* usuario_vacio[] = {""};
        malo = hw;
        malo.users = usuario_vacio;
        malo.user_count = 1;
        CHECK(kr_panel_build_hardware_request(KR_PANEL_ENROLL, "h", kToken, nullptr, &inv, &malo, request, sizeof request,
                                              &count) == KR_ERR_ARGUMENT);
        const kr_partition imposible[] = {{"C:", "", "NTFS", 10, 11}};  // más libre que total
        const kr_disk disco_malo[] = {{"X", "", 10, imposible, 1}};
        malo = hw;
        malo.disks = disco_malo;
        malo.disk_count = 1;
        CHECK(kr_panel_build_hardware_request(KR_PANEL_ENROLL, "h", kToken, nullptr, &inv, &malo, request, sizeof request,
                                              &count) == KR_ERR_ARGUMENT);
        const kr_partition control[] = {{"C:", "eti\x01", "NTFS", 10, 1}};
        const kr_disk disco_control[] = {{"X", "", 10, control, 1}};
        malo.disks = disco_control;
        CHECK(kr_panel_build_hardware_request(KR_PANEL_ENROLL, "h", kToken, nullptr, &inv, &malo, request, sizeof request,
                                              &count) == KR_ERR_ARGUMENT);
        CHECK(kr_panel_build_hardware_request(KR_PANEL_ENROLL, "h", kToken, nullptr, &inv, &hw, request, 200, &count) ==
              KR_ERR_BUFFER);
    }
    {
        uint8_t sid[16] = {1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16};
        size_t length = 0;
        CHECK(kr_panel_build_note_request("h", kToken, sid, "Probé \"x\"\r\nOK", request, sizeof request,
                                          &length) == KR_OK);
        const std::string wire(request, length);
        CHECK(wire.find("POST /api/v1/sesiones/nota ") == 0);
        CHECK(wire.find("01020304-0506-0708-090a-0b0c0d0e0f10") != wire.npos);
        CHECK(wire.find("Probé \\\"x\\\"\\r\\nOK") != wire.npos);
        CHECK(kr_panel_build_note_request("h", kToken, sid, std::string(2001, 'a').c_str(),
                                          request, sizeof request, &length) == KR_ERR_ARGUMENT);
        CHECK(kr_panel_build_note_request("h", kToken, sid, "\xff", request, sizeof request, &length) == KR_ERR_ARGUMENT);
    }
    test_build_heartbeat_and_empty();
    test_build_truncates_by_code_points();
    test_build_rejects_invalid();
    test_account();
    test_access_password();
    test_update();
    test_devices();
    test_battery();
    test_parse_ok();
    test_parse_errors_status();
    test_parse_rejects_malformed();
    test_parse_random_garbage();
    test_random();
    if (failures == 0) std::printf("OK: todas las pruebas del panel\n");
    return failures == 0 ? 0 : 1;
}
