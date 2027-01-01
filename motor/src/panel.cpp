// Cliente del panel web: arma las peticiones de alta y señal y lee sus respuestas.
// Contrato en docs/PANEL.md. Sin sockets ni TLS: el transporte lo pone la aplicación.
//
// Se usa HTTP/1.0 con "Connection: close" a propósito: el servidor no puede responder con
// transferencia fragmentada (chunked) ni mantener la conexión, y el cuerpo queda delimitado
// por Content-Length o por el cierre. Toda la respuesta se trata como no confiable.
#include "kairos/kairos.h"

#include "utf8.h"
#include <cstdio>
#include <cstring>
#include <string>

namespace {

constexpr size_t kMaxHeaders = 8192;
constexpr int kMaxJsonDepth = 16;
constexpr uint32_t kMinCode = 100000000u;
constexpr uint32_t kMaxCode = 999999999u;
constexpr uint32_t kDefaultInterval = 30u;

// ---- Validación y armado del cuerpo JSON -------------------------------------------

// Copia el texto UTF-8 escapado para JSON, recortado a max_chars puntos de código.
// Rechaza UTF-8 inválido (incluidas formas largas y sustitutos) y caracteres de control,
// igual que el panel (\x00-\x1f y \x7f).
bool append_json_text(std::string& out, const char* text, size_t max_chars, bool strict = false) {
    const auto* p = reinterpret_cast<const unsigned char*>(text);
    size_t chars = 0;
    while (*p != 0) {
        const unsigned char c = *p;
        size_t len = 0;
        uint32_t cp = 0;
        if (c < 0x80) {
            len = 1;
            cp = c;
        } else if ((c & 0xE0) == 0xC0) {
            len = 2;
            cp = c & 0x1Fu;
        } else if ((c & 0xF0) == 0xE0) {
            len = 3;
            cp = c & 0x0Fu;
        } else if ((c & 0xF8) == 0xF0) {
            len = 4;
            cp = c & 0x07u;
        } else {
            return false;
        }
        for (size_t i = 1; i < len; ++i) {
            if ((p[i] & 0xC0) != 0x80) return false;  // también corta en el cero final
            cp = (cp << 6) | (p[i] & 0x3Fu);
        }
        static const uint32_t kMinForLen[5] = {0, 0, 0x80, 0x800, 0x10000};
        if (cp < kMinForLen[len] || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) return false;
        if (cp < 0x20 || cp == 0x7F) return false;
        if (strict && chars >= max_chars) return false;
        if (chars < max_chars) {
            if (cp == '"' || cp == '\\') out.push_back('\\');
            out.append(reinterpret_cast<const char*>(p), len);
        }
        ++chars;
        p += len;
    }
    return true;
}

bool one_of(const char* value, const char* const* allowed) {
    for (; *allowed != nullptr; ++allowed) {
        if (std::strcmp(value, *allowed) == 0) return true;
    }
    return false;
}

bool add_field(std::string& body, const char* name, const char* value, size_t max_chars) {
    if (value == nullptr || value[0] == '\0') return true;
    body.append(body.size() > 1 ? ",\"" : "\"").append(name).append("\":\"");
    if (!append_json_text(body, value, max_chars)) return false;
    body.push_back('"');
    return true;
}

void add_number(std::string& body, const char* name, uint64_t value) {
    char n[32];
    std::snprintf(n, sizeof n, "%llu", static_cast<unsigned long long>(value));
    body.append(body.size() > 1 && body.back() != '{' ? ",\"" : "\"").append(name).append("\":").append(n);
}

// Agrega "nombre":"texto" dentro de un objeto anidado (el separador depende de lo anterior).
bool add_nested(std::string& body, const char* name, const char* value, size_t max_chars) {
    if (value == nullptr || value[0] == '\0') return true;
    body.append(body.back() != '{' ? ",\"" : "\"").append(name).append("\":\"");
    if (!append_json_text(body, value, max_chars)) return false;
    body.push_back('"');
    return true;
}

bool add_hardware(std::string& body, const kr_hardware* hw) {
    if (hw == nullptr) return true;
    if (hw->disk_count > KR_PANEL_MAX_DISKS || hw->user_count > KR_PANEL_MAX_USERS ||
        (hw->disk_count > 0 && hw->disks == nullptr) || (hw->user_count > 0 && hw->users == nullptr)) {
        return false;
    }
    if (!add_field(body, "procesador", hw->cpu, 128) || !add_field(body, "memoria", hw->ram, 32) ||
        !add_field(body, "fabricante", hw->manufacturer, 64) || !add_field(body, "modelo", hw->model, 128) ||
        !add_field(body, "usuario_actual", hw->current_user, 64) ||
        !add_field(body, "numero_serie", hw->serial_number, 128) ||
        !add_field(body, "numero_parte", hw->part_number, 128) || !add_field(body, "office", hw->office, 255)) {
        return false;
    }
    if (hw->autostart > 2 || hw->access_configured > 2) return false;
    if (hw->access_configured != 0) {
        body.append(body.size() > 1 ? ",\"acceso_configurado\":" : "\"acceso_configurado\":")
            .append(hw->access_configured == 2 ? "true" : "false");
    }
    if (hw->autostart != 0) {
        body.append(body.size() > 1 ? ",\"inicio_automatico\":" : "\"inicio_automatico\":")
            .append(hw->autostart == 2 ? "true" : "false");
    }
    if (hw->user_count > 0) {
        body.append(body.size() > 1 ? ",\"usuarios\":[" : "\"usuarios\":[");
        for (uint32_t i = 0; i < hw->user_count; ++i) {
            const char* u = hw->users[i];
            if (u == nullptr || u[0] == '\0') return false;
            body.append(i > 0 ? ",\"" : "\"");
            if (!append_json_text(body, u, 64)) return false;
            body.push_back('"');
        }
        body.push_back(']');
    }
    if (hw->disk_count > 0) {
        body.append(body.size() > 1 ? ",\"discos\":[" : "\"discos\":[");
        for (uint32_t i = 0; i < hw->disk_count; ++i) {
            const kr_disk& d = hw->disks[i];
            if (d.partition_count > KR_PANEL_MAX_PARTITIONS || (d.partition_count > 0 && d.partitions == nullptr)) {
                return false;
            }
            body.append(i > 0 ? ",{" : "{");
            if (!add_nested(body, "modelo", d.model, 128) || !add_nested(body, "bus", d.bus, 16)) return false;
            add_number(body, "capacidad", d.size_bytes);
            body.append(",\"particiones\":[");
            for (uint32_t j = 0; j < d.partition_count; ++j) {
                const kr_partition& p = d.partitions[j];
                if (p.free_bytes > p.total_bytes) return false;
                body.append(j > 0 ? ",{" : "{");
                if (!add_nested(body, "unidad", p.mount, 16) || !add_nested(body, "etiqueta", p.label, 64) ||
                    !add_nested(body, "sistema_archivos", p.filesystem, 16)) {
                    return false;
                }
                add_number(body, "total", p.total_bytes);
                add_number(body, "libre", p.free_bytes);
                body.push_back('}');
            }
            body.append("]}");
        }
        body.push_back(']');
    }
    return true;
}

bool valid_host(const char* host) {
    const size_t n = std::strlen(host);
    if (n == 0 || n > 255) return false;
    for (size_t i = 0; i < n; ++i) {
        const char c = host[i];
        const bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' ||
                        c == '-' || c == ':' || c == '[' || c == ']' || c == '_';
        if (!ok) return false;
    }
    return true;
}

// Clave del instalador: ASCII visible, sin espacios, para que nunca rompa la cabecera.
bool valid_key(const char* key) {
    const size_t n = std::strlen(key);
    if (n == 0 || n > 128) return false;
    for (size_t i = 0; i < n; ++i) {
        if (key[i] <= 0x20 || key[i] >= 0x7F) return false;
    }
    return true;
}

// ---- Lectura de la respuesta ------------------------------------------------------

bool iequals(const char* a, size_t alen, const char* b) {
    if (alen != std::strlen(b)) return false;
    for (size_t i = 0; i < alen; ++i) {
        char x = a[i];
        if (x >= 'A' && x <= 'Z') x = static_cast<char>(x - 'A' + 'a');
        if (x != b[i]) return false;
    }
    return true;
}

struct Wipe {
    std::string& text;
    ~Wipe() { for (char& c : text) const_cast<volatile char&>(c) = 0; }
};

// Lector JSON con límite de anidamiento.
struct Json {
    const char* p;
    const char* end;

    void ws() {
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p;
    }
    bool lit(const char* word) {
        const size_t n = std::strlen(word);
        if (static_cast<size_t>(end - p) < n || std::memcmp(p, word, n) != 0) return false;
        p += n;
        return true;
    }
    bool hex4(uint32_t& cp) {
        if (end - p < 4) return false;
        cp = 0;
        for (int i = 0; i < 4; ++i) {
            const char c = *p++;
            cp <<= 4;
            if (c >= '0' && c <= '9') cp |= c - '0';
            else if (c >= 'a' && c <= 'f') cp |= c - 'a' + 10;
            else if (c >= 'A' && c <= 'F') cp |= c - 'A' + 10;
            else return false;
        }
        return true;
    }
    bool unicode(std::string* out) {
        uint32_t cp, low;
        if (!hex4(cp)) return false;
        if (cp >= 0xd800 && cp <= 0xdbff) {
            if (!lit("\\u") || !hex4(low) || low < 0xdc00 || low > 0xdfff) return false;
            cp = 0x10000 + ((cp - 0xd800) << 10) + low - 0xdc00;
        } else if (cp >= 0xdc00 && cp <= 0xdfff) return false;
        if (!out) return true;
        if (cp < 128) out->push_back(static_cast<char>(cp));
        else {
            int shift = cp < 2048 ? 6 : cp < 65536 ? 12 : 18;
            const unsigned lead = shift == 6 ? 0xc0 : shift == 12 ? 0xe0 : 0xf0;
            out->push_back(static_cast<char>(lead | (cp >> shift)));
            while (shift) {
                shift -= 6;
                out->push_back(static_cast<char>(0x80 | ((cp >> shift) & 63)));
            }
        }
        return true;
    }
    bool string(std::string* out, size_t limit = SIZE_MAX) {
        if (p >= end || *p != '"') return false;
        ++p;
        while (p < end) {
            const unsigned char c = static_cast<unsigned char>(*p++);
            if (out && out->size() > limit) return false;
            if (c == '"') return true;
            if (c < 0x20) return false;
            if (c != '\\') {
                if (out != nullptr) out->push_back(static_cast<char>(c));
                continue;
            }
            if (p >= end) return false;
            const char e = *p++;
            char plain = 0;
            switch (e) {
                case '"': plain = '"'; break;
                case '\\': plain = '\\'; break;
                case '/': plain = '/'; break;
                case 'b': plain = '\b'; break;
                case 'f': plain = '\f'; break;
                case 'n': plain = '\n'; break;
                case 'r': plain = '\r'; break;
                case 't': plain = '\t'; break;
                case 'u':
                    if (!unicode(out)) return false;
                    continue;
                default:
                    return false;
            }
            if (out != nullptr) out->push_back(plain);
        }
        return false;
    }
    // Número JSON. Si es entero sin signo representable, lo devuelve en *value.
    bool number(uint64_t* value, bool* is_uint) {
        const char* start = p;
        *is_uint = true;
        *value = 0;
        if (p < end && *p == '-') {
            *is_uint = false;
            ++p;
        }
        if (p >= end || *p < '0' || *p > '9') return false;
        if (*p == '0' && p + 1 < end && p[1] >= '0' && p[1] <= '9') return false;  // sin ceros a la izquierda
        while (p < end && *p >= '0' && *p <= '9') {
            const unsigned digit = static_cast<unsigned>(*p - '0');
            if (*value > (UINT64_MAX - digit) / 10) *is_uint = false;
            if (*is_uint) *value = *value * 10 + digit;
            ++p;
        }
        if (p < end && *p == '.') {
            *is_uint = false;
            ++p;
            if (p >= end || *p < '0' || *p > '9') return false;
            while (p < end && *p >= '0' && *p <= '9') ++p;
        }
        if (p < end && (*p == 'e' || *p == 'E')) {
            *is_uint = false;
            ++p;
            if (p < end && (*p == '+' || *p == '-')) ++p;
            if (p >= end || *p < '0' || *p > '9') return false;
            while (p < end && *p >= '0' && *p <= '9') ++p;
        }
        return p > start;
    }
    bool take(const char* token) {
        ws();
        return lit(token);
    }
    bool boolean(int& result) {
        if (lit("true")) result = 1;
        else if (lit("false")) result = 0;
        else return false;
        return true;
    }
    template<class T>
    bool integer(T& result, uint64_t maximum) {
        uint64_t n;
        bool ok;
        if (!number(&n, &ok) || !ok || n > maximum) return false;
        result = static_cast<T>(n);
        return true;
    }
    template<size_t N>
    bool text(char (&result)[N]) {
        std::string value;
        value.reserve(N + 4);  // también cubre el último escape Unicode antes de rechazar un exceso
        Wipe wipe{value};
        if (!string(&value, N - 1) || !valid_utf8(reinterpret_cast<const uint8_t*>(value.data()), value.size()))
            return false;
        for (unsigned char c : value) if (c < 32 || c == 127) return false;
        std::memcpy(result, value.c_str(), value.size() + 1);
        return true;
    }
    bool field(std::string& key) {
        ws();
        key.clear();
        if (!string(&key, 32) || !take(":")) return false;
        ws();
        return true;
    }
    bool skip(int depth) {
        if (depth > kMaxJsonDepth) return false;
        ws();
        if (p >= end) return false;
        if (*p == '"') return string(nullptr);
        if (*p == '{' || *p == '[') {
            const char close = *p == '{' ? '}' : ']';
            const bool object = *p == '{';
            ++p;
            ws();
            if (p < end && *p == close) {
                ++p;
                return true;
            }
            for (;;) {
                if (object) {
                    ws();
                    if (!string(nullptr)) return false;
                    ws();
                    if (p >= end || *p != ':') return false;
                    ++p;
                }
                if (!skip(depth + 1)) return false;
                ws();
                if (p >= end) return false;
                if (*p == ',') {
                    ++p;
                    continue;
                }
                if (*p != close) return false;
                ++p;
                return true;
            }
        }
        if (lit("true") || lit("false") || lit("null")) return true;
        uint64_t v = 0;
        bool u = false;
        return number(&v, &u);
    }
};

bool read_device(Json& j, kr_panel_device& d) {
    if (!j.take("{")) return false;
    d = {};
    d.online_seconds = d.last_seen_seconds = d.battery = d.charging = d.linked = -1;
    // Los 13 primeros son obligatorios; «vinculado» y «cuenta» llegan con la versión 2 (entrada 044).
    // Un campo desconocido se saltea, para que una versión nueva del panel no deje sin lista a esta app.
    static const char* const names[] = {"codigo", "nombre", "alias", "sistema", "version_sistema", "cliente",
        "en_linea", "en_linea_segundos", "ultima_senal_segundos", "bateria", "cargando", "tiene_clave", "version_kairos",
        "vinculado", "cuenta"};
    constexpr unsigned fields = sizeof names / sizeof *names, required = 13;
    unsigned seen = 0;
    std::string key;
    do {
        if (!j.field(key)) return false;
        unsigned i = 0;
        while (i < fields && key != names[i]) ++i;
        if (i == fields) {
            if (!j.skip(0)) return false;
            continue;
        }
        if (seen & (1u << i)) return false;
        seen |= 1u << i;
        bool ok = false;
        switch (i) {
            case 0: ok = j.integer(d.code, kMaxCode) && d.code >= kMinCode; break;
            case 1: ok = j.text(d.name); break;
            case 2: ok = j.text(d.alias); break;
            case 3: ok = j.text(d.system); break;
            case 4: ok = j.text(d.system_version); break;
            case 5: ok = j.text(d.client); break;
            case 6: ok = j.boolean(d.online); break;
            case 7: ok = j.lit("null") || j.integer(d.online_seconds, INT64_MAX); break;
            case 8: ok = j.lit("null") || j.integer(d.last_seen_seconds, INT64_MAX); break;
            case 9: ok = j.lit("null") || j.integer(d.battery, 100); break;
            case 10: ok = j.lit("null") || j.boolean(d.charging); break;
            case 11: ok = j.boolean(d.has_password); break;
            case 12: ok = j.text(d.kairos_version); break;
            case 13: ok = j.boolean(d.linked); break;
            case 14: ok = j.text(d.account); break;
        }
        if (!ok) return false;
    } while (j.take(","));
    return (seen & ((1u << required) - 1)) == (1u << required) - 1 && j.take("}");
}

bool read_devices(Json& j, kr_device_op op, int status, kr_panel_device* devices,
                  size_t capacity, kr_device_reply& reply) {
    if (!j.take("{")) return false;
    std::string key;
    if (status != 200) {
        if (status < 400 || status > 599 || !j.field(key) || key != "error" || !j.text(reply.error) ||
            !*reply.error) return false;
    } else if (op == KR_DEVICE_VIEW) {
        if (!j.field(key) || key != "clave" || !j.text(reply.password)) return false;
    } else if (op == KR_DEVICE_LINK || op == KR_DEVICE_UNLINK) {
        bool seenCode = false, seenLinked = false;
        do {
            if (!j.field(key)) return false;
            if (key == "codigo" && !seenCode) {
                uint32_t code = 0;
                if (!j.integer(code, kMaxCode) || code < kMinCode) return false;
                seenCode = true;
            } else if (key == "vinculado" && !seenLinked) {
                if (!j.boolean(reply.linked)) return false;
                seenLinked = true;
            } else {
                return false;
            }
        } while (j.take(","));
        if (!seenCode || !seenLinked || reply.linked != (op == KR_DEVICE_LINK)) return false;
    } else if (op == KR_DEVICE_LIST || op == KR_DEVICE_LIST_ALL) {
        // {"version": 2, "administrador": bool, "equipos": [...]} o, con un panel anterior, {"equipos": [...]}.
        bool seenList = false, seenVersion = false, seenAdmin = false;
        do {
            if (!j.field(key)) return false;
            if (key == "version" && !seenVersion) {
                unsigned version = 0;
                if (!j.integer(version, 1000) || version < 2) return false;
                seenVersion = true;
            } else if (key == "administrador" && !seenAdmin) {
                if (!j.boolean(reply.admin)) return false;
                seenAdmin = true;
            } else if (key == "equipos" && !seenList) {
                seenList = true;
                if (!j.take("[")) return false;
                if (!j.take("]")) {
                    do {
                        if (reply.count >= capacity || reply.count >= KR_PANEL_MAX_DEVICES ||
                            !read_device(j, devices[reply.count])) return false;
                        ++reply.count;
                    } while (j.take(","));
                    if (!j.take("]")) return false;
                }
            } else {
                return false;
            }
        } while (j.take(","));
        if (!seenList) return false;
    }
    if (!j.take("}")) return false;
    j.ws();
    return j.p == j.end;
}

kr_status parse_body(const char* body, size_t len, kr_panel_reply* reply) {
    Json j{body, body + len};
    bool seen_account = false, seen_name = false, quoted_code = false;
    bool seen_code = false, seen_interval = false, seen_new = false;
    j.ws();
    if (j.p >= j.end || *j.p != '{') return KR_ERR_FORMAT;
    ++j.p;
    j.ws();
    if (j.p < j.end && *j.p == '}') {
        ++j.p;
    } else {
        for (;;) {
            std::string key;
            j.ws();
            if (!j.string(&key)) return KR_ERR_FORMAT;
            j.ws();
            if (j.p >= j.end || *j.p != ':') return KR_ERR_FORMAT;
            ++j.p;
            j.ws();
            if (key == "codigo" || key == "intervalo") {
                bool& seen = key == "codigo" ? seen_code : seen_interval;
                if (seen) return KR_ERR_FORMAT;  // claves repetidas: ambiguo
                seen = true;
                uint64_t v = 0;
                bool is_uint = false;
                const bool quoted = key == "codigo" && j.lit("\"");
                if (!j.number(&v, &is_uint) || !is_uint) return KR_ERR_FORMAT;
                if (quoted) {
                    if (!j.lit("\"")) return KR_ERR_FORMAT;
                    quoted_code = true;
                }
                if (key == "codigo") {
                    if (v < kMinCode || v > kMaxCode) return KR_ERR_FORMAT;
                    reply->code = static_cast<uint32_t>(v);
                } else {
                    if (v < KR_PANEL_MIN_INTERVAL) v = KR_PANEL_MIN_INTERVAL;
                    if (v > KR_PANEL_MAX_INTERVAL) v = KR_PANEL_MAX_INTERVAL;
                    reply->interval = static_cast<uint32_t>(v);
                }
            } else if (key == "cuenta" || key == "nombre") {
                const bool account = key == "cuenta";
                bool& seen = account ? seen_account : seen_name;
                std::string value;
                if (seen || !j.string(&value) ||
                    value.size() >= (account ? sizeof reply->account : sizeof reply->name) ||
                    !valid_utf8(reinterpret_cast<const uint8_t*>(value.data()), value.size())) return KR_ERR_FORMAT;
                size_t count = 0;
                for (unsigned char c : value) {
                    if (c < 32 || c == 127) return KR_ERR_FORMAT;
                    if ((c & 0xc0) != 0x80) ++count;
                }
                if (count > (account ? 150u : 301u)) return KR_ERR_FORMAT;
                seen = true;
                std::memcpy(account ? reply->account : reply->name, value.c_str(), value.size() + 1);
            } else if (key == "nuevo") {
                if (seen_new) return KR_ERR_FORMAT;
                seen_new = true;
                if (j.lit("true")) {
                    reply->is_new = 1;
                } else if (!j.lit("false")) {
                    return KR_ERR_FORMAT;
                }
            } else if (!j.skip(1)) {
                return KR_ERR_FORMAT;
            }
            j.ws();
            if (j.p >= j.end) return KR_ERR_FORMAT;
            if (*j.p == ',') {
                ++j.p;
                continue;
            }
            if (*j.p != '}') return KR_ERR_FORMAT;
            ++j.p;
            break;
        }
    }
    j.ws();
    if (j.p != j.end) return KR_ERR_FORMAT;  // nada después del objeto
    // Vincular admite también el ID decimal entre comillas. El alta histórica
    // sin campo de cuenta conserva su contrato numérico estricto.
    if (!seen_code || (quoted_code && !seen_account)) return KR_ERR_FORMAT;
    return KR_OK;
}

kr_status request(const char* path, const char* host, const uint8_t* device_token, const char* enroll_key,
                  const std::string& body, char* out, size_t out_size, size_t* written) {
    static const char kHex[] = "0123456789abcdef";
    char token_hex[KR_DEVICE_TOKEN_SIZE * 2 + 1];
    for (size_t i = 0; i < KR_DEVICE_TOKEN_SIZE; ++i) {
        token_hex[2 * i] = kHex[device_token[i] >> 4];
        token_hex[2 * i + 1] = kHex[device_token[i] & 0x0F];
    }
    token_hex[KR_DEVICE_TOKEN_SIZE * 2] = '\0';

    std::string req;
    req.reserve(1024 + body.size());
    req.append("POST ").append(path).append(" HTTP/1.0\r\n");
    req.append("Host: ").append(host).append("\r\n");
    req.append("User-Agent: KairosRemote/").append(kr_version()).append("\r\n");
    req.append("Authorization: Bearer ").append(token_hex).append("\r\n");
    if (enroll_key != nullptr && enroll_key[0] != '\0') {
        req.append("X-Kairos-Alta: ").append(enroll_key).append("\r\n");
    }
    char length[32];
    std::snprintf(length, sizeof length, "%u", static_cast<unsigned>(body.size()));
    req.append("Content-Type: application/json\r\nAccept: application/json\r\nContent-Length: ")
        .append(length)
        .append("\r\nConnection: close\r\n\r\n")
        .append(body);
    // El token no queda en memoria más de lo necesario.
    volatile char* wipe = token_hex;
    for (size_t i = 0; i < sizeof token_hex; ++i) wipe[i] = 0;

    if (req.size() > KR_PANEL_MAX_REQUEST || req.size() > out_size) {
        for (auto& c : req) const_cast<volatile char&>(c) = 0;
        return KR_ERR_BUFFER;
    }
    std::memcpy(out, req.data(), req.size());
    *written = req.size();
    for (auto& c : req) const_cast<volatile char&>(c) = 0;
    return KR_OK;
}

}  // namespace

extern "C" kr_status kr_panel_build_request(kr_panel_op op, const char* host,
                                            const uint8_t device_token[KR_DEVICE_TOKEN_SIZE],
                                            const char* enroll_key, const kr_inventory* inventory, char* out,
                                            size_t out_size, size_t* written) {
    return kr_panel_build_inventory_request(op,host,device_token,enroll_key,inventory,nullptr,nullptr,out,out_size,written);
}

extern "C" kr_status kr_panel_build_inventory_request(kr_panel_op op, const char* host,
                                        const uint8_t device_token[KR_DEVICE_TOKEN_SIZE],
                                        const char* enroll_key, const kr_inventory* inventory, const char* cpu, const char* ram, char* out,
                                        size_t out_size, size_t* written) {
    kr_hardware hw = {};
    hw.cpu = cpu;
    hw.ram = ram;
    return kr_panel_build_hardware_request(op, host, device_token, enroll_key, inventory, &hw, out, out_size, written);
}

extern "C" kr_status kr_panel_build_hardware_request(kr_panel_op op, const char* host,
                                                     const uint8_t device_token[KR_DEVICE_TOKEN_SIZE],
                                                     const char* enroll_key, const kr_inventory* inventory,
                                                     const kr_hardware* hardware, char* out, size_t out_size,
                                                     size_t* written) try {
    if (written != nullptr) *written = 0;
    if ((op != KR_PANEL_ENROLL && op != KR_PANEL_HEARTBEAT) || host == nullptr || device_token == nullptr ||
        out == nullptr || written == nullptr || !valid_host(host)) {
        return KR_ERR_ARGUMENT;
    }
    if (enroll_key != nullptr && enroll_key[0] != '\0' && !valid_key(enroll_key)) return KR_ERR_ARGUMENT;
    uint8_t zero = 0;
    for (size_t i = 0; i < KR_DEVICE_TOKEN_SIZE; ++i) zero |= device_token[i];
    if (zero == 0) return KR_ERR_ARGUMENT;  // un token nulo es un error del llamador

    std::string body = "{";
    if (inventory != nullptr) {
        static const char* const kSystems[] = {"windows", "android", nullptr};
        static const char* const kArchs[] = {"x86", "x64", "arm", "arm64", "x86_64", nullptr};
        if (inventory->os_name != nullptr && inventory->os_name[0] != '\0' && !one_of(inventory->os_name, kSystems)) {
            return KR_ERR_ARGUMENT;
        }
        if (inventory->arch != nullptr && inventory->arch[0] != '\0' && !one_of(inventory->arch, kArchs)) {
            return KR_ERR_ARGUMENT;
        }
        if (!add_field(body, "nombre_equipo", inventory->device_name, 128) ||
            !add_field(body, "sistema", inventory->os_name, 16) ||
            !add_field(body, "version_sistema", inventory->os_version, 128) ||
            !add_field(body, "arquitectura", inventory->arch, 16) ||
            !add_field(body, "version_kairos", inventory->kairos_version, 32)) {
            return KR_ERR_ARGUMENT;
        }
    }
    if (op == KR_PANEL_HEARTBEAT && inventory) {
        if (inventory->has_battery == 0) {
            if (body.size() > 1) body += ',';
            body += R"("bateria":null,"cargando":null)";
        } else {
            if (inventory->has_battery != 1 || inventory->battery < 0 || inventory->battery > 100 ||
                (inventory->charging != 0 && inventory->charging != 1)) return KR_ERR_ARGUMENT;
            add_number(body, "bateria", static_cast<unsigned>(inventory->battery));
            body += inventory->charging ? R"(,"cargando":true)" : R"(,"cargando":false)";
        }
    }
    if (!add_hardware(body, hardware)) return KR_ERR_ARGUMENT;
    body.push_back('}');

    return request(op == KR_PANEL_ENROLL ? "/api/v1/enroll" : "/api/v1/heartbeat",
                   host, device_token, op == KR_PANEL_ENROLL ? enroll_key : nullptr, body, out, out_size, written);
} catch (...) { return KR_ERR_SYSTEM; }

extern "C" kr_status kr_panel_build_account_request(const char* host, const uint8_t* token,
                                                   const char* username, const char* password,
                                                   char* out, size_t out_size, size_t* written) try {
    if (written) *written = 0;
    if (!written || !out || !token || !host || !valid_host(host) || (!username != !password)) return KR_ERR_ARGUMENT;
    uint8_t any = 0;
    for (size_t i = 0; i < KR_DEVICE_TOKEN_SIZE; ++i) any |= token[i];
    if (!any) return KR_ERR_ARGUMENT;
    std::string body;
    body.reserve(2048);
    Wipe wipe{body};
    body = "{";
    if (username) {
        if (!*username || !*password) return KR_ERR_ARGUMENT;
        body += R"("usuario":")";
        if (!append_json_text(body, username, 150, true)) return KR_ERR_ARGUMENT;
        body += R"(","clave":")";
        if (!append_json_text(body, password, 128, true)) return KR_ERR_ARGUMENT;
        body += '"';
    }
    body += '}';
    return request(username ? "/api/v1/vincular" : "/api/v1/desvincular", host, token, nullptr,
                   body, out, out_size, written);
} catch (...) { return KR_ERR_SYSTEM; }

extern "C" kr_status kr_panel_build_access_password_request(const char* host, const uint8_t* token,
    const char* password, char* out, size_t out_size, size_t* written) try {
    if (written) *written = 0;
    if (!written || !out || !host || !valid_host(host) || !token || !password || std::strlen(password) > 128)
        return KR_ERR_ARGUMENT;
    uint8_t any = 0;
    for (size_t i = 0; i < KR_DEVICE_TOKEN_SIZE; ++i) any |= token[i];
    if (!any) return KR_ERR_ARGUMENT;
    std::string body;
    body.reserve(272);  // Incluso si hay que escapar cada byte, no se reasigna la contraseña.
    Wipe wipe{body};
    body = R"({"clave":")";
    if (!append_json_text(body, password, 128, true)) return KR_ERR_ARGUMENT;
    body += "\"}";
    return request("/api/v1/equipo/clave-acceso", host, token, nullptr, body, out, out_size, written);
} catch (...) { return KR_ERR_SYSTEM; }

extern "C" kr_status kr_panel_build_device_request(kr_device_op op, const char* host, const uint8_t* token,
    uint32_t code, const char* password, char* out, size_t out_size, size_t* written) try {
    if (written) *written = 0;
    if (!written || !out || !host || !valid_host(host) || !token ||
        (op < KR_DEVICE_LIST || op > KR_DEVICE_LIST_ALL) ||
        (op == KR_DEVICE_LIST || op == KR_DEVICE_LIST_ALL ? code != 0 : code < kMinCode || code > kMaxCode) ||
        (op == KR_DEVICE_SAVE) != (password != nullptr)) return KR_ERR_ARGUMENT;
    uint8_t any = 0;
    for (size_t i = 0; i < KR_DEVICE_TOKEN_SIZE; ++i) any |= token[i];
    if (!any) return KR_ERR_ARGUMENT;
    std::string body;
    body.reserve(512);
    Wipe wipe{body};
    body += '{';
    if (op == KR_DEVICE_LIST || op == KR_DEVICE_LIST_ALL) {
        // Entrada 045: «todos» pide la lista completa; el panel solo la da a un administrador.
        body += op == KR_DEVICE_LIST_ALL ? R"("version":2,"todos":true)" : R"("version":2,"todos":false)";
    } else if (op == KR_DEVICE_LINK || op == KR_DEVICE_UNLINK) {
        add_number(body, "codigo", code);
        body += op == KR_DEVICE_LINK ? R"(,"vincular":true)" : R"(,"vincular":false)";
    } else {
        add_number(body, "codigo", code);
        if (op == KR_DEVICE_VIEW) body += R"(,"accion":"ver")";
        else {
            body += R"(,"accion":"guardar","clave":")";
            if (std::strlen(password) > 128 || !append_json_text(body, password, 128, true)) return KR_ERR_ARGUMENT;
            body += '"';
        }
    }
    body += '}';
    const char* path = op == KR_DEVICE_LIST || op == KR_DEVICE_LIST_ALL ? "/api/v1/equipos" :
        op == KR_DEVICE_LINK || op == KR_DEVICE_UNLINK ? "/api/v1/equipos/vincular" : "/api/v1/equipos/clave";
    return request(path, host, token, nullptr, body, out, out_size, written);
} catch (...) { return KR_ERR_SYSTEM; }

namespace {
kr_status read_http(const uint8_t* data, size_t size, int peer_closed, size_t limit, int& status,
                    const char*& body, size_t& body_len) {
    if (size > limit) return KR_ERR_FORMAT;

    const char* text = reinterpret_cast<const char*>(data);
    // Fin de las cabeceras.
    size_t header_end = 0;
    const size_t search = size < kMaxHeaders ? size : kMaxHeaders;
    for (size_t i = 0; i + 3 < search; ++i) {
        if (text[i] == '\r' && text[i + 1] == '\n' && text[i + 2] == '\r' && text[i + 3] == '\n') {
            header_end = i + 4;
            break;
        }
    }
    if (header_end == 0) {
        if (size >= kMaxHeaders || peer_closed) return KR_ERR_FORMAT;
        return KR_NEED_MORE;
    }

    // Línea de estado: "HTTP/1.x NNN ..."
    if (header_end < 16 || std::memcmp(text, "HTTP/1.", 7) != 0 || (text[7] != '0' && text[7] != '1') ||
        text[8] != ' ') {
        return KR_ERR_FORMAT;
    }
    for (int i = 9; i < 12; ++i) {
        if (text[i] < '0' || text[i] > '9') return KR_ERR_FORMAT;
    }
    if (text[12] != ' ' && text[12] != '\r') return KR_ERR_FORMAT;
    status = (text[9] - '0') * 100 + (text[10] - '0') * 10 + (text[11] - '0');
    if (status < 100) return KR_ERR_FORMAT;

    // Cabeceras: solo interesan Content-Length y que no haya Transfer-Encoding.
    bool has_length = false;
    size_t content_length = 0;
    size_t line = 0;
    while (line < header_end && !(text[line] == '\r' && text[line + 1] == '\n')) ++line;
    line += 2;  // salta la línea de estado
    while (line + 2 <= header_end - 2) {
        size_t eol = line;
        while (eol < header_end && !(text[eol] == '\r' && text[eol + 1] == '\n')) ++eol;
        if (eol == line) break;
        const char* colon = static_cast<const char*>(std::memchr(text + line, ':', eol - line));
        if (colon == nullptr) return KR_ERR_FORMAT;
        const size_t name_len = static_cast<size_t>(colon - (text + line));
        const char* v = colon + 1;
        const char* vend = text + eol;
        while (v < vend && (*v == ' ' || *v == '\t')) ++v;
        while (vend > v && (vend[-1] == ' ' || vend[-1] == '\t')) --vend;
        if (iequals(text + line, name_len, "transfer-encoding")) return KR_ERR_FORMAT;
        if (iequals(text + line, name_len, "content-length")) {
            if (v == vend || vend - v > 8) return KR_ERR_FORMAT;  // hasta 99 MB (actualizaciones, entrada 047)
            size_t n = 0;
            for (const char* d = v; d < vend; ++d) {
                if (*d < '0' || *d > '9') return KR_ERR_FORMAT;
                n = n * 10 + static_cast<size_t>(*d - '0');
            }
            if (n > limit - header_end || (has_length && n != content_length)) return KR_ERR_FORMAT;
            has_length = true;
            content_length = n;
        }
        line = eol + 2;
    }

    const size_t available = size - header_end;
    body_len = available;
    if (has_length) {
        if (available < content_length) return peer_closed ? KR_ERR_FORMAT : KR_NEED_MORE;
        body_len = content_length;
    } else if (!peer_closed) {
        return KR_NEED_MORE;  // sin Content-Length el cuerpo termina con el cierre
    }

    body = text + header_end;
    return KR_OK;
}
}  // namespace

extern "C" kr_status kr_panel_parse_device_response(kr_device_op op, const uint8_t* data, size_t size,
    int peer_closed, kr_panel_device* devices, size_t capacity, kr_device_reply* reply) try {
    if (!reply) return KR_ERR_ARGUMENT;
    *reply = {};
    reply->admin = -1;
    if ((!data && size) || ((op == KR_DEVICE_LIST || op == KR_DEVICE_LIST_ALL) && !devices) ||
        op < KR_DEVICE_LIST || op > KR_DEVICE_LIST_ALL) return KR_ERR_ARGUMENT;
    int status;
    const char* body;
    size_t len;
    const bool list = op == KR_DEVICE_LIST || op == KR_DEVICE_LIST_ALL;
    const size_t limit = list ? KR_PANEL_MAX_DEVICE_RESPONSE : KR_PANEL_MAX_RESPONSE;
    const auto result = read_http(data, size, peer_closed, limit, status, body, len);
    if (result != KR_OK) return result;
    Json j{body, body + len};
    if (j.end != reinterpret_cast<const char*>(data) + size ||
        !read_devices(j, op, status, devices, capacity, *reply)) {
        *reply = {};
        return KR_ERR_FORMAT;
    }
    reply->http_status = status;
    return KR_OK;
} catch (...) { *reply = {}; return KR_ERR_SYSTEM; }

extern "C" kr_status kr_panel_parse_response(const uint8_t* data, size_t size, int peer_closed,
                                             kr_panel_reply* reply) {
    if (!reply || (!data && size)) return KR_ERR_ARGUMENT;
    *reply = {};
    reply->interval = kDefaultInterval;
    int status;
    const char* body;
    size_t body_len;
    const auto result = read_http(data, size, peer_closed, KR_PANEL_MAX_RESPONSE, status, body, body_len);
    if (result != KR_OK) return result;
    if (status < 200 || status > 299) {
        reply->http_status = status;  // los errores no necesitan cuerpo
        return KR_OK;
    }
    kr_status st;
    try { st = parse_body(body, body_len, reply); }
    catch (...) { st = KR_ERR_SYSTEM; }
    if (st != KR_OK) {
        *reply = {};
        reply->interval = kDefaultInterval;
        reply->is_new = 0;
        return st;
    }
    reply->http_status = status;
    return KR_OK;
}

// ---- Actualización de la app (entrada 047) ----------------------------------------

extern "C" kr_status kr_panel_build_update_request(int download, const char* host, const uint8_t* token,
    const char* arch, char* out, size_t out_size, size_t* written) try {
    if (written) *written = 0;
    if (!written || !out || !host || !valid_host(host) || !token || !arch ||
        (std::strcmp(arch, "x86") != 0 && std::strcmp(arch, "x64") != 0)) return KR_ERR_ARGUMENT;
    uint8_t any = 0;
    for (size_t i = 0; i < KR_DEVICE_TOKEN_SIZE; ++i) any |= token[i];
    if (!any) return KR_ERR_ARGUMENT;
    std::string body = std::string(R"({"arquitectura":")") + arch + "\"}";
    return request(download ? "/api/v1/actualizacion/descargar" : "/api/v1/actualizacion", host, token, nullptr,
                   body, out, out_size, written);
} catch (...) { return KR_ERR_SYSTEM; }

extern "C" kr_status kr_panel_parse_update_info(const uint8_t* data, size_t size, int peer_closed,
                                                kr_update_info* info) try {
    if (!info) return KR_ERR_ARGUMENT;
    *info = {};
    if (!data && size) return KR_ERR_ARGUMENT;
    int status;
    const char* body;
    size_t len;
    const auto result = read_http(data, size, peer_closed, KR_PANEL_MAX_RESPONSE, status, body, len);
    if (result != KR_OK) return result;
    Json j{body, body + len};
    std::string key;
    bool ok = j.take("{");
    if (ok && status != 200) {
        ok = status >= 400 && status <= 599 && j.field(key) && key == "error" && j.text(info->error) && *info->error;
    } else if (ok) {
        bool seenVersion = false, seenHash = false, seenSize = false;
        do {
            if (!j.field(key)) { ok = false; break; }
            if (key == "version" && !seenVersion) {
                ok = j.text(info->version) && *info->version;
                for (const char* c = info->version; ok && *c; ++c) ok = (*c >= '0' && *c <= '9') || *c == '.';
                seenVersion = true;
            } else if (key == "sha256" && !seenHash) {
                ok = j.text(info->sha256) && std::strlen(info->sha256) == 64;
                for (const char* c = info->sha256; ok && *c; ++c) ok = (*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'f');
                seenHash = true;
            } else if (key == "tamano" && !seenSize) {
                ok = j.integer(info->size, KR_PANEL_MAX_UPDATE) && info->size > 0;
                seenSize = true;
            } else {
                ok = j.skip(0);  // campos nuevos del panel: se saltean
            }
        } while (ok && j.take(","));
        ok = ok && seenVersion && seenHash && seenSize;
    }
    ok = ok && j.take("}");
    j.ws();
    if (!ok || j.p != j.end) {
        *info = {};
        return KR_ERR_FORMAT;
    }
    info->http_status = status;
    return KR_OK;
} catch (...) { *info = {}; return KR_ERR_SYSTEM; }

extern "C" kr_status kr_panel_parse_update_file(const uint8_t* data, size_t size, int peer_closed, int* http_status,
                                                size_t* offset, size_t* length) try {
    if (!http_status || !offset || !length || (!data && size)) return KR_ERR_ARGUMENT;
    *http_status = 0;
    *offset = *length = 0;
    int status;
    const char* body;
    size_t len;
    const auto result = read_http(data, size, peer_closed, KR_PANEL_MAX_UPDATE + kMaxHeaders, status, body, len);
    if (result != KR_OK) return result;
    *http_status = status;
    *offset = static_cast<size_t>(body - reinterpret_cast<const char*>(data));
    *length = len;
    return KR_OK;
} catch (...) { return KR_ERR_SYSTEM; }

extern "C" kr_status kr_panel_build_note_request(const char* host, const uint8_t* token, const uint8_t* session,
    const char* note, char* out, size_t capacity, size_t* written) try {
    if (written) *written = 0;
    if (!written || !out || !host || !valid_host(host) || !token || !session || !note || !*note)
        return KR_ERR_ARGUMENT;
    uint8_t any = 0;
    for (size_t i = 0; i < KR_DEVICE_TOKEN_SIZE; ++i) any |= token[i];
    if (!any) return KR_ERR_ARGUMENT;
    std::string body = "{\"sesion\":\"";
    constexpr char hex[] = "0123456789abcdef";
    any = 0;
    for (size_t i = 0; i < KR_SESSION_ID_SIZE; ++i) {
        if (i == 4 || i == 6 || i == 8 || i == 10) body += '-';
        any |= session[i];
        body += hex[session[i] >> 4];
        body += hex[session[i] & 15];
    }
    const size_t n = std::strlen(note);
    if (!any || n > 8000 || !valid_utf8(reinterpret_cast<const uint8_t*>(note), n)) return KR_ERR_ARGUMENT;
    body += "\",\"nota\":\"";
    size_t chars = 0;
    for (size_t i = 0; i < n; ++i) {
        const unsigned char c = static_cast<unsigned char>(note[i]);
        if ((c & 0xc0) != 0x80 && ++chars > 2000) return KR_ERR_ARGUMENT;
        if (c == '\n') body += "\\n";
        else if (c == '\r') body += "\\r";
        else if (c == '\t') body += "\\t";
        else {
            if (c < 32) return KR_ERR_ARGUMENT;
            if (c == '"' || c == '\\') body += '\\';
            body += note[i];
        }
    }
    body += "\"}";
    return request("/api/v1/sesiones/nota", host, token, nullptr, body, out, capacity, written);
} catch (...) { return KR_ERR_SYSTEM; }
