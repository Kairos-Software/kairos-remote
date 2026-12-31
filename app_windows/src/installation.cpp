// Integración voluntaria en el perfil de Windows. Nunca se toca HKLM.
#include "installation.h"
#include <windows.h>
#include <sddl.h>
#pragma warning(push)
#pragma warning(disable : 4091)
#include <shlobj.h>
#pragma warning(pop)
#include <cwchar>
#include <vector>

namespace installation {
namespace {
std::wstring testRoot, testRegistry;  // solo pruebas (use_test_location)
std::wstring runKeyName() {
    return testRegistry.empty() ? L"Software\\Microsoft\\Windows\\CurrentVersion\\Run" : testRegistry + L"\\Run";
}
std::wstring uninstallKeyName() {
    return testRegistry.empty() ? L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\KairosRemote"
                                : testRegistry + L"\\Uninstall";
}
#define runKey runKeyName().c_str()
#define uninstallKey uninstallKeyName().c_str()
std::wstring folder(int id, const wchar_t* suffix) {
    if (!testRoot.empty()) return testRoot + (id == CSIDL_PROGRAMS ? L"\\Menu" : L"") + suffix;
    wchar_t root[MAX_PATH]{};
    if (FAILED(SHGetFolderPathW(nullptr, id, nullptr, SHGFP_TYPE_CURRENT, root))) return {};
    return std::wstring(root) + suffix;
}
std::wstring directory() { return folder(CSIDL_LOCAL_APPDATA, L"\\Programs\\Kairos Remote"); }
std::wstring target() { return folder(CSIDL_LOCAL_APPDATA, L"\\Programs\\Kairos Remote\\KairosRemote.exe"); }
std::wstring shortcut() { return folder(CSIDL_PROGRAMS, L"\\Kairos Remote.lnk"); }
std::wstring module() {
    wchar_t path[MAX_PATH]{};
    const DWORD size = GetModuleFileNameW(nullptr, path, MAX_PATH);
    return size && size < MAX_PATH ? path : L"";
}
bool store(const wchar_t* key, const wchar_t* name, const std::wstring& value) {
    HKEY k = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, key, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr)) return false;
    const LONG status = value.empty() ? RegDeleteValueW(k, name) :
        RegSetValueExW(k, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()),
                       static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(k);
    return !status || (value.empty() && status == ERROR_FILE_NOT_FOUND);
}
bool make_shortcut(const std::wstring& path) {
    const auto link = shortcut();
    if (link.empty()) return false;
    const auto slash = link.find_last_of(L'\\');
    if (slash != std::wstring::npos) SHCreateDirectoryExW(nullptr, link.substr(0, slash).c_str(), nullptr);
    // Si el hilo ya inició COM en otro modo (RPC_E_CHANGED_MODE), COM igual se puede usar.
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr) && hr != RPC_E_CHANGED_MODE) return false;
    IShellLinkW* shell = nullptr;
    IPersistFile* file = nullptr;
    const bool ok = SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                                IID_IShellLinkW, reinterpret_cast<void**>(&shell))) &&
        SUCCEEDED(shell->SetPath(path.c_str())) && SUCCEEDED(shell->SetWorkingDirectory(directory().c_str())) &&
        SUCCEEDED(shell->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file))) &&
        SUCCEEDED(file->Save(link.c_str(), TRUE));
    if (file) file->Release();
    if (shell) shell->Release();
    if (SUCCEEDED(hr)) CoUninitialize();
    return ok;
}

// Reemplaza el ejecutable instalado. Si está en uso, Windows no deja sobrescribirlo pero sí
// cambiarle el nombre: la copia vieja sigue funcionando hasta que se cierra.
bool replace_target(const std::wstring& source, const std::wstring& path) {
    const auto temp = path + L".nuevo";
    DeleteFileW(temp.c_str());  // resto de un intento anterior
    if (!CopyFileW(source.c_str(), temp.c_str(), FALSE)) return false;
    // El archivo es nuestro y la persona eligió instalarlo: sin la marca de «descargado de
    // internet», Windows no pregunta nada al iniciarlo con la sesión.
    DeleteFileW((temp + L":Zone.Identifier").c_str());
    if (MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
    for (unsigned i = 0; i < 20; ++i) {
        wchar_t suffix[24];
        swprintf(suffix, 24, L".viejo%u", i);
        const auto aside = path + suffix;
        DeleteFileW(aside.c_str());
        if (!MoveFileExW(path.c_str(), aside.c_str(), MOVEFILE_REPLACE_EXISTING)) continue;
        if (MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_WRITE_THROUGH)) return true;
        MoveFileExW(aside.c_str(), path.c_str(), 0);  // devolver la vieja a su lugar
        break;
    }
    DeleteFileW(temp.c_str());
    return false;
}

std::vector<unsigned> parts(const std::wstring& v) {
    std::vector<unsigned> out;
    unsigned n = 0;
    bool digit = false;
    for (wchar_t c : v) {
        if (c >= L'0' && c <= L'9') {
            n = n * 10 + static_cast<unsigned>(c - L'0');
            digit = true;
            if (n > 65535) return {};
        } else if (c == L'.' && digit) {
            out.push_back(n);
            n = 0;
            digit = false;
        } else {
            return {};
        }
    }
    if (!digit) return {};
    out.push_back(n);
    return out.size() <= 4 ? out : std::vector<unsigned>{};
}
}  // namespace

void use_test_location(const std::wstring& root, const std::wstring& registry_base) {
    testRoot = root;
    testRegistry = registry_base;
}

int compare_versions(const std::wstring& a, const std::wstring& b) {
    auto x = parts(a), y = parts(b);
    if (x.empty() || y.empty()) return x.empty() == y.empty() ? 0 : (x.empty() ? -1 : 1);
    x.resize(4, 0);
    y.resize(4, 0);
    for (size_t i = 0; i < 4; ++i)
        if (x[i] != y[i]) return x[i] < y[i] ? -1 : 1;
    return 0;
}

std::wstring version_of(const std::wstring& path) {
    DWORD ignored = 0;
    const DWORD size = GetFileVersionInfoSizeW(path.c_str(), &ignored);
    if (!size) return {};
    std::vector<BYTE> data(size);
    VS_FIXEDFILEINFO* info = nullptr;
    UINT length = 0;
    if (!GetFileVersionInfoW(path.c_str(), 0, size, data.data()) ||
        !VerQueryValueW(data.data(), L"\\", reinterpret_cast<void**>(&info), &length) || !info ||
        length < sizeof *info || info->dwSignature != 0xFEEF04BD) return {};
    wchar_t text[48];
    swprintf(text, 48, L"%u.%u.%u.%u", HIWORD(info->dwFileVersionMS), LOWORD(info->dwFileVersionMS),
             HIWORD(info->dwFileVersionLS), LOWORD(info->dwFileVersionLS));
    return text;
}

std::wstring mutex_name() {
    std::wstring name = L"Local\\KairosRemote.Principal";
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) return name;
    DWORD size = 0;
    GetTokenInformation(token, TokenUser, nullptr, 0, &size);
    std::vector<BYTE> data(size);
    LPWSTR sid = nullptr;
    if (size && GetTokenInformation(token, TokenUser, data.data(), size, &size) &&
        ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(data.data())->User.Sid, &sid)) {
        name += L".";
        name += sid;
        LocalFree(sid);
    }
    CloseHandle(token);
    return name;
}
std::wstring running_version() { return version_of(module()); }
std::wstring installed_version() { return version_of(target()); }
bool outdated() {
    return installed() && !current() && compare_versions(running_version(), installed_version()) > 0;
}
void cleanup() {
    const auto path = target();
    if (path.empty()) return;
    DeleteFileW((path + L".nuevo").c_str());
    for (unsigned i = 0; i < 20; ++i) {
        wchar_t suffix[24];
        swprintf(suffix, 24, L".viejo%u", i);
        DeleteFileW((path + suffix).c_str());  // falla en silencio si todavía está en uso
    }
}

bool current() {
    const auto path = target();
    return !path.empty() && !_wcsicmp(module().c_str(), path.c_str());
}
bool installed() {
    const DWORD attr = GetFileAttributesW(target().c_str());
    if (attr == INVALID_FILE_ATTRIBUTES || (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT))) return false;
    wchar_t value[MAX_PATH + 40]{};
    DWORD bytes = sizeof value;
    return !RegGetValueW(HKEY_CURRENT_USER, uninstallKey, L"UninstallString", RRF_RT_REG_SZ,
                         nullptr, value, &bytes) && command(target(), L"/desinstalar") == value;
}
bool startup() {
    wchar_t value[MAX_PATH + 40]{};
    DWORD bytes = sizeof value;
    return !RegGetValueW(HKEY_CURRENT_USER, runKey, L"KairosRemote", RRF_RT_REG_SZ, nullptr, value, &bytes) && *value;
}
bool set_startup(bool enabled) {
    if (!enabled) return store(runKey, L"KairosRemote", {});
    const auto cmd = command(installed() ? target() : module(), L"/segundo-plano");
    return !cmd.empty() && cmd.size() <= 260 && store(runKey, L"KairosRemote", cmd);
}
bool install() { return install_from(module()); }

bool install_from(const std::wstring& source) {
    const auto path = target(), dir = directory();
    if (path.empty() || dir.empty() || source.empty() || path.size() >= MAX_PATH - 7) return false;
    const bool start = startup();
    const int status = SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    if (status != ERROR_SUCCESS && status != ERROR_ALREADY_EXISTS) return false;
    if (_wcsicmp(source.c_str(), path.c_str()) != 0 && !replace_target(source, path)) return false;
    make_shortcut(path);  // sin acceso directo la app igual queda instalada y se inicia con Windows
    const std::wstring version = version_of(path);
    const std::wstring shown = version.size() > 2 ? version.substr(0, version.rfind(L'.')) : L"0.8.0";
    return store(uninstallKey, L"DisplayName", L"Kairos Remote") &&
        store(uninstallKey, L"Publisher", L"Grupo Kairos") &&
        store(uninstallKey, L"DisplayVersion", shown) &&
        store(uninstallKey, L"DisplayIcon", path) &&
        store(uninstallKey, L"UninstallString", command(path, L"/desinstalar")) &&
        (!start || set_startup(true));
}
bool uninstall() {
    if (!current()) return false;
    const auto link = shortcut(), dir = directory();
    if (link.empty() || dir.empty() || !set_startup(false)) return false;
    if (!DeleteFileW(link.c_str()) && GetLastError() != ERROR_FILE_NOT_FOUND) return false;
    // Windows no permite borrar el ejecutable en uso. Se retira del directorio
    // de instalación con nombre temporal, sin ejecutar comandos ni pedir UAC.
    wchar_t temp[MAX_PATH]{}, retired[MAX_PATH]{};
    const DWORD size = GetTempPathW(MAX_PATH, temp);
    if (!size || size >= MAX_PATH || !GetTempFileNameW(temp, L"KRU", 0, retired)) return false;
    if (!MoveFileExW(target().c_str(), retired, MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(retired);
        return false;
    }
    DeleteFileW(retired);  // si sigue mapeado, queda para la limpieza de temporales
    RemoveDirectoryW(dir.c_str());  // solo si está vacío
    const LONG status = RegDeleteKeyW(HKEY_CURRENT_USER, uninstallKey);
    return !status || status == ERROR_FILE_NOT_FOUND;
}
bool launch() { return launch_with(nullptr); }
bool launch_with(const wchar_t* option) {
    const auto path = target();
    auto cmd = command(path, option);
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    if (cmd.empty() || !CreateProcessW(path.c_str(), &cmd[0], nullptr, nullptr, FALSE, 0, nullptr,
                                       directory().c_str(), &si, &pi)) return false;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return true;
}
}  // namespace installation
