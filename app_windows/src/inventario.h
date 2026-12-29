// Inventario del equipo que se informa al panel en el alta y en cada señal.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct Particion {
    std::string unidad;           // "C:"
    std::string etiqueta;         // UTF-8
    std::string sistema_archivos; // "NTFS"
    uint64_t total = 0;
    uint64_t libre = 0;
};

struct Disco {
    long numero = -1;             // \\.\PhysicalDriveN; -1 = particiones sin disco identificado
    std::string modelo;           // marca y modelo informados por el disco
    std::string bus;              // "SATA", "NVMe", "USB"...
    uint64_t capacidad = 0;
    std::vector<Particion> particiones;
};

struct Inventario {
    std::string cpu, ram;
    std::string nombre_equipo;    // UTF-8
    std::string version_sistema;  // por ejemplo "Windows 7 SP1 (6.1.7601)"
    std::string arquitectura;     // del sistema, no del proceso: "x86", "x64", "arm" o "arm64"
    std::string fabricante, modelo;      // del equipo (BIOS); vacío si Windows no lo informa
    std::string usuario_actual;          // quien ejecuta la app
    std::vector<std::string> usuarios;   // cuentas locales habilitadas
    std::vector<Disco> discos;
};

Inventario leer_inventario();
// El nombre se publica al cargar o aplicar los ajustes. El trabajador puede
// consultarlo entre dos inventarios sin volver a enumerar discos y usuarios.
bool normalizeDeviceName(std::wstring& name);
std::wstring windowsDeviceName();
bool setDeviceName(std::wstring name);
std::string nombre_visible();
struct BatteryStatus {
    int percent = -1;
    bool charging = false;
};
BatteryStatus batteryStatus(unsigned flags, unsigned percent, unsigned ac);
BatteryStatus readBattery();
std::string utf8(const std::wstring& w);
// Texto de un descriptor de almacenamiento: ASCII con relleno de espacios, sin controles.
std::string limpiar_ascii(const char* datos, size_t maximo);
const char* nombre_bus(unsigned long tipo);
