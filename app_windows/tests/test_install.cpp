// Instalación y actualización (entrada 042) en una carpeta temporal y una clave de registro de
// prueba: nunca toca la instalación real de quien ejecuta las pruebas.
#include "installation.h"

#include <windows.h>
#include <shellapi.h>

#include <cstdio>
#include <cwchar>
#include <string>

namespace {
int failures = 0;
#define CHECK(cond)                                                       \
    do {                                                                  \
        if (!(cond)) {                                                    \
            std::printf("FALLA %s:%d: %s\n", __FILE__, __LINE__, #cond); \
            ++failures;                                                   \
        }                                                                 \
    } while (0)

bool exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

std::wstring self() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    return path;
}

void test_versions() {
    using installation::compare_versions;
    CHECK(compare_versions(L"0.5.5.0", L"0.4.0.0") > 0);
    CHECK(compare_versions(L"0.4.0", L"0.4.0.0") == 0);
    CHECK(compare_versions(L"0.10.0", L"0.9.9") > 0);
    CHECK(compare_versions(L"1.0", L"0.99.99.99") > 0);
    CHECK(compare_versions(L"0.4.1", L"0.5.0") < 0);
    CHECK(compare_versions(L"", L"0.1") < 0);           // sin versión: más vieja que cualquiera
    CHECK(compare_versions(L"0.1", L"") > 0);
    CHECK(compare_versions(L"", L"x") == 0);
    CHECK(compare_versions(L"1..2", L"1.0.2") < 0);     // inválida
    CHECK(compare_versions(L"1.2.3.4.5", L"1.2.3.4") < 0);
    CHECK(compare_versions(L"70000.0", L"1.0") < 0);
    CHECK(compare_versions(L"0.5.0 ", L"0.4.0") < 0);
    CHECK(installation::version_of(self()) == L"0.8.1.0");
    CHECK(installation::version_of(L"C:\\no\\existe.exe").empty());
}

void test_install(const std::wstring& root) {
    const std::wstring dir = root + L"\\Programs\\Kairos Remote", target = dir + L"\\KairosRemote.exe";
    CHECK(!installation::installed() && !installation::outdated());
    CHECK(installation::install());
    CHECK(installation::installed() && exists(target) && exists(root + L"\\Menu\\Kairos Remote.lnk"));
    CHECK(installation::installed_version() == installation::running_version());
    CHECK(!installation::outdated());  // misma versión: no hay que actualizar

    // Un intento anterior interrumpido dejó el temporal: no impide instalar.
    HANDLE leftover = CreateFileW((target + L".nuevo").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    CHECK(leftover != INVALID_HANDLE_VALUE);
    if (leftover != INVALID_HANDLE_VALUE) CloseHandle(leftover);
    CHECK(installation::install() && !exists(target + L".nuevo"));

    // La copia instalada está en ejecución: se aparta y se reemplaza sin cerrarla.
    std::wstring cmd = installation::command(target, L"--esperar");
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    const BOOL started = CreateProcessW(target.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
                                        dir.c_str(), &si, &pi);
    CHECK(started);
    if (started) {
        Sleep(300);
        CHECK(WaitForSingleObject(pi.hProcess, 0) == WAIT_TIMEOUT);
        CHECK(installation::install());
        CHECK(exists(target) && exists(target + L".viejo0"));
        CHECK(installation::installed_version() == L"0.8.1.0");
        installation::cleanup();
        CHECK(exists(target + L".viejo0"));  // todavía en uso: queda para después
        TerminateProcess(pi.hProcess, 0);
        WaitForSingleObject(pi.hProcess, 5000);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
        Sleep(200);
        installation::cleanup();
        CHECK(!exists(target + L".viejo0"));
    }

    // La marca de «descargado de internet» no pasa a la copia instalada.
    const std::wstring source = root + L"\\descargado.exe";
    CHECK(CopyFileW(self().c_str(), source.c_str(), FALSE));
    HANDLE zone = CreateFileW((source + L":Zone.Identifier").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0,
                              nullptr);
    CHECK(zone != INVALID_HANDLE_VALUE);
    if (zone != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(zone, "[ZoneTransfer]\r\nZoneId=3\r\n", 26, &written, nullptr);
        CloseHandle(zone);
    }
    CHECK(exists(source + L":Zone.Identifier"));

    // Inicio con Windows en la clave de prueba.
    CHECK(installation::set_startup(true) && installation::startup());
    CHECK(installation::install() && installation::startup());  // reinstalar conserva el inicio
    CHECK(installation::set_startup(false) && !installation::startup());
}

void test_zone_copy(const std::wstring& root) {
    // Instalar desde un ejecutable con marca de internet (otro proceso, el «descargado»).
    const std::wstring source = root + L"\\descargado.exe", target = root + L"\\Programs\\Kairos Remote\\KairosRemote.exe";
    DeleteFileW(target.c_str());
    std::wstring cmd = installation::command(source, L"--instalar");
    STARTUPINFOW si{};
    si.cb = sizeof si;
    PROCESS_INFORMATION pi{};
    CHECK(CreateProcessW(source.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, root.c_str(), &si,
                         &pi));
    if (!pi.hProcess) return;
    CHECK(WaitForSingleObject(pi.hProcess, 15000) == WAIT_OBJECT_0);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CHECK(code == 0);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    CHECK(exists(target) && !exists(target + L":Zone.Identifier"));
}
}  // namespace

int wmain(int argc, wchar_t** argv) {
    if (argc == 2 && !std::wcscmp(argv[1], L"--esperar")) {
        Sleep(15000);
        return 0;
    }
    wchar_t temp[MAX_PATH]{};
    GetTempPathW(MAX_PATH, temp);
    // El proceso hijo de --instalar recibe la misma carpeta por la variable de entorno.
    wchar_t inherited[MAX_PATH]{};
    std::wstring root;
    if (GetEnvironmentVariableW(L"KR_PRUEBA_INSTALACION", inherited, MAX_PATH)) {
        root = inherited;
    } else {
        root = std::wstring(temp) + L"kr-instalacion-" + std::to_wstring(GetCurrentProcessId());
        CreateDirectoryW(root.c_str(), nullptr);
        SetEnvironmentVariableW(L"KR_PRUEBA_INSTALACION", root.c_str());
    }
    const std::wstring registry = L"Software\\KairosRemotePruebas\\" + root.substr(root.find_last_of(L'\\') + 1);
    installation::use_test_location(root, registry);
    if (argc == 2 && !std::wcscmp(argv[1], L"--instalar")) return installation::install() ? 0 : 1;

    test_versions();
    test_install(root);
    test_zone_copy(root);

    RegDeleteTreeW(HKEY_CURRENT_USER, registry.c_str());
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\KairosRemotePruebas");  // solo si quedó vacía
    SHFILEOPSTRUCTW op{};
    std::wstring from = root + L'\0';
    op.wFunc = FO_DELETE;
    op.pFrom = from.c_str();
    op.fFlags = FOF_NO_UI;
    SHFileOperationW(&op);
    if (failures == 0) std::printf("OK: instalación, actualización en uso, marca de internet e inicio con Windows\n");
    return failures == 0 ? 0 : 1;
}
