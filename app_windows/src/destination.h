#pragma once
#include <string>
#include <cstdint>

enum class Destination { invalid, self, candidate };

inline Destination checkDestination(const std::wstring& value, uint32_t local) {
    if (value.size() != 9 || value.front() == L'0' ||
        value.find_first_not_of(L"0123456789") != std::wstring::npos)
        return Destination::invalid;
    return value == std::to_wstring(local) ? Destination::self : Destination::candidate;
}
