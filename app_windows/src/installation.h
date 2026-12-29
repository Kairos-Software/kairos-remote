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
bool uninstall();
bool launch();
std::wstring mutex_name();
}  // namespace installation
