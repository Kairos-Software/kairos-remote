// Inventario del equipo. RtlGetVersion se carga en tiempo de ejecución: GetVersionEx miente
// desde Windows 8.1 si el manifiesto no declara el sistema.
#include "inventario.h"

#include <windows.h>

#include <cstdio>

namespace {

typedef LONG(WINAPI* RtlGetVersionFn)(OSVERSIONINFOEXW*);

std::string nombre_sistema(const OSVERSIONINFOEXW& v) {
    const bool servidor = v.wProductType != VER_NT_WORKSTATION;
    const DWORD M = v.dwMajorVersion, m = v.dwMinorVersion, b = v.dwBuildNumber;
    if (servidor) return "Windows Server";
    if (M == 6 && m == 0) return "Windows Vista";
    if (M == 6 && m == 1) return "Windows 7";
    if (M == 6 && m == 2) return "Windows 8";
    if (M == 6 && m == 3) return "Windows 8.1";
    if (M == 10 && m == 0) return b >= 22000 ? "Windows 11" : "Windows 10";
    return "Windows";
}

}  // namespace

std::string utf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

Inventario leer_inventario() {
    Inventario inv;

    wchar_t nombre[MAX_COMPUTERNAME_LENGTH + 1] = {};
    DWORD n = MAX_COMPUTERNAME_LENGTH + 1;
    if (GetComputerNameW(nombre, &n)) inv.nombre_equipo = utf8(std::wstring(nombre, n));

    OSVERSIONINFOEXW v = {};
    v.dwOSVersionInfoSize = sizeof v;
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    auto rtl = ntdll ? reinterpret_cast<RtlGetVersionFn>(GetProcAddress(ntdll, "RtlGetVersion")) : nullptr;
    if (rtl != nullptr && rtl(&v) == 0) {
        char texto[160];
        std::string sp;
        if (v.wServicePackMajor > 0) {
            char s[16];
            std::snprintf(s, sizeof s, " SP%u", static_cast<unsigned>(v.wServicePackMajor));
            sp = s;
        }
        std::snprintf(texto, sizeof texto, "%s%s (%lu.%lu.%lu)", nombre_sistema(v).c_str(), sp.c_str(),
                      v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber);
        inv.version_sistema = texto;
    }

    SYSTEM_INFO si = {};
    GetNativeSystemInfo(&si);
    switch (si.wProcessorArchitecture) {
        case PROCESSOR_ARCHITECTURE_AMD64: inv.arquitectura = "x64"; break;
        case PROCESSOR_ARCHITECTURE_INTEL: inv.arquitectura = "x86"; break;
        case PROCESSOR_ARCHITECTURE_ARM: inv.arquitectura = "arm"; break;
        case 12: inv.arquitectura = "arm64"; break;  // PROCESSOR_ARCHITECTURE_ARM64 (no está en el SDK 7.1A)
        default: break;
    }
    return inv;
}
