// Identidad del equipo protegida con DPAPI.
//
// Formato del contenido descifrado (41 bytes): "KRID", versión 1, token de 32 bytes y el ID
// en little-endian. DPAPI lo ata a la cuenta de Windows del usuario; con el servicio y el
// instalador (etapa futura) pasará a %ProgramData% con alcance de máquina y permisos solo
// para SYSTEM y Administradores.
#include "identidad.h"

#include <windows.h>
#include <wincrypt.h>
// shlobj.h del SDK 7.1A (v141_xp, Vista) dispara C4091 con compiladores nuevos.
#pragma warning(push)
#pragma warning(disable : 4091)
#include <shlobj.h>
#pragma warning(pop)

#include <cstring>
#include <vector>

namespace {

const wchar_t kArchivo[] = L"\\identidad.bin";
const char kEntropia[] = "KairosRemote/identidad/v1";
constexpr size_t kTamano = 4 + 1 + KR_DEVICE_TOKEN_SIZE + 4;

DATA_BLOB blob_entropia() {
    DATA_BLOB e;
    e.pbData = reinterpret_cast<BYTE*>(const_cast<char*>(kEntropia));
    e.cbData = static_cast<DWORD>(sizeof kEntropia - 1);
    return e;
}

bool leer_archivo(const std::wstring& ruta, std::vector<uint8_t>* datos, bool* no_existe) {
    *no_existe = false;
    HANDLE h = CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) {
        const DWORD e = GetLastError();
        *no_existe = e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND;
        return false;
    }
    LARGE_INTEGER size = {};
    bool ok = GetFileSizeEx(h, &size) != 0 && size.QuadPart > 0 && size.QuadPart < 64 * 1024;
    if (ok) {
        datos->resize(static_cast<size_t>(size.QuadPart));
        DWORD leidos = 0;
        ok = ReadFile(h, datos->data(), static_cast<DWORD>(datos->size()), &leidos, nullptr) != 0 &&
             leidos == datos->size();
    }
    CloseHandle(h);
    return ok;
}

bool write_protected(const std::wstring& destino, DATA_BLOB cifrado) {
    const std::wstring temporal = destino + L".nuevo";
    bool ok = false;
    HANDLE h = CreateFileW(temporal.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h != INVALID_HANDLE_VALUE) {
        DWORD escritos = 0;
        ok = WriteFile(h, cifrado.pbData, cifrado.cbData, &escritos, nullptr) != 0 && escritos == cifrado.cbData &&
             FlushFileBuffers(h) != 0;
        CloseHandle(h);
        ok = ok && MoveFileExW(temporal.c_str(), destino.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
        if (!ok) DeleteFileW(temporal.c_str());
    }
    LocalFree(cifrado.pbData);
    return ok;
}

}  // namespace

std::wstring carpeta_datos_predeterminada() {
    wchar_t base[MAX_PATH] = {};
    if (FAILED(SHGetFolderPathW(nullptr, CSIDL_LOCAL_APPDATA, nullptr, SHGFP_TYPE_CURRENT, base))) {
        return std::wstring();
    }
    return std::wstring(base) + L"\\KairosRemote\\equipo";
}

Carga cargar_identidad(const std::wstring& carpeta, Identidad* out) {
    *out = Identidad();
    std::vector<uint8_t> cifrado;
    bool no_existe = false;
    if (!leer_archivo(carpeta + kArchivo, &cifrado, &no_existe)) return no_existe ? Carga::NoExiste : Carga::Error;

    DATA_BLOB in = {static_cast<DWORD>(cifrado.size()), cifrado.data()};
    DATA_BLOB entropia = blob_entropia();
    DATA_BLOB plano = {};
    if (!CryptUnprotectData(&in, nullptr, &entropia, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &plano)) {
        return Carga::Danada;
    }
    Carga resultado = Carga::Danada;
    if (plano.cbData == kTamano && std::memcmp(plano.pbData, "KRID", 4) == 0 && plano.pbData[4] == 1) {
        std::memcpy(out->token, plano.pbData + 5, KR_DEVICE_TOKEN_SIZE);
        const uint8_t* c = plano.pbData + 5 + KR_DEVICE_TOKEN_SIZE;
        out->codigo = static_cast<uint32_t>(c[0]) | (static_cast<uint32_t>(c[1]) << 8) |
                      (static_cast<uint32_t>(c[2]) << 16) | (static_cast<uint32_t>(c[3]) << 24);
        uint8_t algo = 0;
        for (const uint8_t b : out->token) algo |= b;
        const bool codigo_ok = out->codigo == 0 || (out->codigo >= 100000000u && out->codigo <= 999999999u);
        resultado = (algo != 0 && codigo_ok) ? Carga::Ok : Carga::Danada;
        if (resultado != Carga::Ok) borrar(out);
    }
    SecureZeroMemory(plano.pbData, plano.cbData);
    LocalFree(plano.pbData);
    return resultado;
}

bool guardar_identidad(const std::wstring& carpeta, const Identidad& id) {
    if (carpeta.empty()) return false;
    const int creada = SHCreateDirectoryExW(nullptr, carpeta.c_str(), nullptr);
    if (creada != ERROR_SUCCESS && creada != ERROR_ALREADY_EXISTS && creada != ERROR_FILE_EXISTS) return false;

    uint8_t plano[kTamano];
    std::memcpy(plano, "KRID", 4);
    plano[4] = 1;
    std::memcpy(plano + 5, id.token, KR_DEVICE_TOKEN_SIZE);
    uint8_t* c = plano + 5 + KR_DEVICE_TOKEN_SIZE;
    c[0] = static_cast<uint8_t>(id.codigo);
    c[1] = static_cast<uint8_t>(id.codigo >> 8);
    c[2] = static_cast<uint8_t>(id.codigo >> 16);
    c[3] = static_cast<uint8_t>(id.codigo >> 24);

    DATA_BLOB in = {static_cast<DWORD>(sizeof plano), plano};
    DATA_BLOB entropia = blob_entropia();
    DATA_BLOB cifrado = {};
    const BOOL protegido = CryptProtectData(&in, L"Kairos Remote", &entropia, nullptr, nullptr,
                                            CRYPTPROTECT_UI_FORBIDDEN, &cifrado);
    SecureZeroMemory(plano, sizeof plano);
    if (!protegido) return false;

    return write_protected(carpeta + kArchivo, cifrado);
}

namespace {
// DPAPI autentica también la entropía. Un ID distinto no puede abrir la prueba anterior.
bool writeAccess(const std::wstring& folder, uint32_t code, BYTE* data, DWORD size) {
    if (folder.empty() || !data || code < 100000000 || code > 999999999) return false;
    DATA_BLOB entropy{sizeof code, reinterpret_cast<BYTE*>(&code)};
    DATA_BLOB input{size, data}, encrypted{};
    if (!CryptProtectData(&input, L"Kairos Remote", &entropy, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &encrypted)) return false;
    return write_protected(folder + L"\\acceso.bin", encrypted);
}

// Formatos descifrados: prueba sola (32), o prueba + versión + 0..128 bytes.
// Sin contraseña queda una baja pendiente, que nunca sirve para autorizar un acceso.
Carga readAccess(const std::wstring& folder, uint32_t code, uint8_t* proof, char* pending) {
    SecureZeroMemory(proof, 32);
    if (pending) SecureZeroMemory(pending, 129);
    if (folder.empty() || code < 100000000 || code > 999999999) return Carga::Error;
    std::vector<uint8_t> data;
    bool missing;
    if (!leer_archivo(folder + L"\\acceso.bin", &data, &missing)) return missing ? Carga::NoExiste : Carga::Error;
    DATA_BLOB entropy{sizeof code, reinterpret_cast<BYTE*>(&code)};
    DATA_BLOB encrypted{static_cast<DWORD>(data.size()), data.data()}, plain{};
    if (!CryptUnprotectData(&encrypted, nullptr, &entropy, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &plain)) return Carga::Danada;
    Carga result = Carga::Danada;
    if (plain.cbData == 32) {
        result = pending ? Carga::NoExiste : Carga::Ok;
    } else if (plain.cbData >= 33 && plain.cbData <= 161 && plain.pbData[32] == 1 &&
               !std::memchr(plain.pbData + 33, 0, plain.cbData - 33)) {
        result = pending || plain.cbData > 33 ? Carga::Ok : Carga::NoExiste;
        if (pending) std::memcpy(pending, plain.pbData + 33, plain.cbData - 33);
    }
    if (result == Carga::Ok) std::memcpy(proof, plain.pbData, 32);
    SecureZeroMemory(plain.pbData, plain.cbData);
    LocalFree(plain.pbData);
    return result;
}
}  // namespace

bool save_access(const std::wstring& folder, uint32_t code, uint8_t proof[32]) {
    return writeAccess(folder, code, proof, 32);
}

bool save_pending_access(const std::wstring& folder, uint32_t code, const uint8_t* proof, const char* password) {
    if (!password || (proof != nullptr) != (*password != 0) || std::strlen(password) > 128) return false;
    const DWORD length = static_cast<DWORD>(std::strlen(password));
    BYTE data[33 + 128]{};
    if (proof) std::memcpy(data, proof, 32);
    data[32] = 1;
    std::memcpy(data + 33, password, length);
    const bool ok = writeAccess(folder, code, data, 33 + length);
    SecureZeroMemory(data, sizeof data);
    return ok;
}

bool load_access(const std::wstring& folder, uint32_t code, uint8_t proof[32]) {
    return proof && readAccess(folder, code, proof, nullptr) == Carga::Ok;
}

Carga load_pending_access(const std::wstring& folder, uint32_t code, uint8_t (&proof)[32], char (&password)[129]) {
    return readAccess(folder, code, proof, password);
}

bool remove_access(const std::wstring& folder) {
    if (folder.empty()) return false;
    if (DeleteFileW((folder + L"\\acceso.bin").c_str())) return true;
    const DWORD error = GetLastError();
    return error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND;
}

void apartar_identidad_danada(const std::wstring& carpeta) {
    const std::wstring ruta = carpeta + kArchivo;
    MoveFileExW(ruta.c_str(), (ruta + L".danado").c_str(), MOVEFILE_REPLACE_EXISTING);
}

bool nueva_identidad(Identidad* out) {
    *out = Identidad();
    return kr_random_bytes(out->token, sizeof out->token) == KR_OK;
}

void borrar(Identidad* id) {
    SecureZeroMemory(id->token, sizeof id->token);
    id->codigo = 0;
}
