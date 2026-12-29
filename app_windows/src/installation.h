#pragma once
#include <string>

namespace installation {
inline std::wstring command(const std::wstring& path, const wchar_t* option) {
    if (path.empty() || path.find_first_of(L"\"\r\n") != std::wstring::npos) return {};
    std::wstring result = L"\"" + path + L"\"";
    if (option && *option) result += std::wstring(L" ") + option;
    return result;
}
bool installed();
bool current();
bool startup();
bool set_startup(bool enabled);
bool install();
// Entrada 047: instala (o actualiza) la copia del usuario desde otro .exe, por ejemplo uno descargado.
bool install_from(const std::wstring& source);
bool uninstall();
bool launch();
// Entrada 042: lanza la copia instalada con una opción (por ejemplo /segundo-plano).
bool launch_with(const wchar_t* option);
std::wstring mutex_name();

// Entrada 042: actualizar la copia instalada con un .exe más nuevo, también mientras la
// instalada está en uso (se aparta con otro nombre y se reemplaza).
std::wstring version_of(const std::wstring& path);   // "0.5.0.0" o "" si no tiene
std::wstring running_version();
std::wstring installed_version();
int compare_versions(const std::wstring& a, const std::wstring& b);  // <0, 0, >0
bool outdated();       // hay una instalada más vieja que este ejecutable
void cleanup();        // borra copias apartadas que ya no están en uso
// Mensaje registrado: «la instalada se actualizó; reiniciá cuando no haya sesión».
const wchar_t* const kUpdatedMessage = L"KairosRemote.Actualizado.v1";

// Solo pruebas: carpeta y clave del registro propias, para no tocar la instalación real.
void use_test_location(const std::wstring& root, const std::wstring& registry_base);
}  // namespace installation
