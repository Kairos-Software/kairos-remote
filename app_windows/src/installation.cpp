// Integración voluntaria en el perfil de Windows. Nunca se toca HKLM.
#include "installation.h"
#include <windows.h>
#include <sddl.h>
#pragma warning(push)
#pragma warning(disable : 4091)
#include <shlobj.h>
#pragma warning(pop)
#include <vector>

namespace installation {
namespace {
constexpr wchar_t runKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t uninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\KairosRemote";
std::wstring folder(int id, const wchar_t* suffix) {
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
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (FAILED(hr)) return false;
    IShellLinkW* shell = nullptr;
    IPersistFile* file = nullptr;
    const bool ok = SUCCEEDED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                                IID_IShellLinkW, reinterpret_cast<void**>(&shell))) &&
        SUCCEEDED(shell->SetPath(path.c_str())) && SUCCEEDED(shell->SetWorkingDirectory(directory().c_str())) &&
        SUCCEEDED(shell->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file))) &&
        SUCCEEDED(file->Save(link.c_str(), TRUE));
    if (file) file->Release();
    if (shell) shell->Release();
    CoUninitialize();
    return ok;
}
}  // namespace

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
bool install() {
    const auto path = target(), dir = directory(), source = module();
    if (path.empty() || dir.empty() || source.empty() || path.size() >= MAX_PATH - 7) return false;
    const bool start = startup();
    const int status = SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
    if (status != ERROR_SUCCESS && status != ERROR_ALREADY_EXISTS) return false;
    if (!current()) {
        const auto temp = path + L".nuevo";
        if (!CopyFileW(source.c_str(), temp.c_str(), TRUE)) return false;
        if (!MoveFileExW(temp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
            DeleteFileW(temp.c_str());
            return false;
        }
    }
    return make_shortcut(path) &&
        store(uninstallKey, L"DisplayName", L"Kairos Remote") &&
        store(uninstallKey, L"Publisher", L"Grupo Kairos") &&
        store(uninstallKey, L"DisplayVersion", L"0.5.0") &&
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
bool launch() {
    const auto path = target();
    auto cmd = command(path, nullptr);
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
