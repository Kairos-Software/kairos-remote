// Inventario del equipo que se informa al panel en el alta y en cada señal.
#pragma once

#include <string>

struct Inventario {
    std::string cpu, ram;
    std::string nombre_equipo;    // UTF-8
    std::string version_sistema;  // por ejemplo "Windows 7 SP1 (6.1.7601)"
    std::string arquitectura;     // del sistema, no del proceso: "x86", "x64", "arm" o "arm64"
};

Inventario leer_inventario();
std::string utf8(const std::wstring& w);
