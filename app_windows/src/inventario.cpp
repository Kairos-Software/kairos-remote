// Inventario del equipo. RtlGetVersion se carga en tiempo de ejecución: GetVersionEx miente
// desde Windows 8.1 si el manifiesto no declara el sistema.
// Discos, particiones y usuarios (entrada 032): IOCTL de almacenamiento y NetUserEnum, todo
// disponible en Vista y sin permisos de administrador (los discos se abren sin acceso de lectura).
#include "inventario.h"

#include <windows.h>
#include <winioctl.h>
#include <lm.h>

#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

BatteryStatus batteryStatus(unsigned flags, unsigned percent, unsigned ac) {
    if ((flags & 128) || percent > 100) return {};
    return {static_cast<int>(percent), ac == 1};
}

BatteryStatus readBattery() {
    SYSTEM_POWER_STATUS status{};
    if (!GetSystemPowerStatus(&status)) return {};
    return batteryStatus(status.BatteryFlag, status.BatteryLifePercent, status.ACLineStatus);
}

namespace {

SRWLOCK nameLock = SRWLOCK_INIT;
wchar_t appliedName[129]{};  // hasta 64 puntos de código UTF-16, más el terminador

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

std::string leer_registro(HKEY raiz, const wchar_t* ruta, const wchar_t* valor) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(raiz, ruta, 0, KEY_READ, &key) != ERROR_SUCCESS) return std::string();
    wchar_t texto[160] = {};
    DWORD bytes = sizeof texto - sizeof(wchar_t), tipo = 0;
    std::wstring r;
    if (RegQueryValueExW(key, valor, nullptr, &tipo, reinterpret_cast<BYTE*>(texto), &bytes) == ERROR_SUCCESS &&
        tipo == REG_SZ) {
        r = texto;
    }
    RegCloseKey(key);
    while (!r.empty() && r.back() == L' ') r.pop_back();
    return utf8(r);
}

// Discos físicos: \\.\PhysicalDrive0..31. Sin acceso de lectura alcanza para el modelo y el tamaño.
std::map<DWORD, Disco> leer_discos() {
    std::map<DWORD, Disco> discos;
    for (DWORD n = 0; n < 32; ++n) {
        wchar_t ruta[40];
        swprintf(ruta, 40, L"\\\\.\\PhysicalDrive%lu", n);
        HANDLE h = CreateFileW(ruta, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h == INVALID_HANDLE_VALUE) continue;
        Disco d;
        d.numero = static_cast<long>(n);
        STORAGE_PROPERTY_QUERY q = {};
        q.PropertyId = StorageDeviceProperty;
        q.QueryType = PropertyStandardQuery;
        alignas(8) char buf[1024] = {};
        DWORD leidos = 0;
        if (DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, buf, sizeof buf, &leidos, nullptr) &&
            leidos >= sizeof(STORAGE_DEVICE_DESCRIPTOR)) {
            const auto* desc = reinterpret_cast<const STORAGE_DEVICE_DESCRIPTOR*>(buf);
            std::string marca, producto;
            if (desc->VendorIdOffset > 0 && desc->VendorIdOffset < leidos)
                marca = limpiar_ascii(buf + desc->VendorIdOffset, leidos - desc->VendorIdOffset);
            if (desc->ProductIdOffset > 0 && desc->ProductIdOffset < leidos)
                producto = limpiar_ascii(buf + desc->ProductIdOffset, leidos - desc->ProductIdOffset);
            d.modelo = marca.empty() ? producto : producto.empty() ? marca : marca + " " + producto;
            d.bus = nombre_bus(static_cast<unsigned long>(desc->BusType));
        }
        // Lugar de sobra: el controlador agrega datos de particiones después de DISK_GEOMETRY_EX.
        alignas(8) char geobuf[512] = {};
        if (DeviceIoControl(h, IOCTL_DISK_GET_DRIVE_GEOMETRY_EX, nullptr, 0, geobuf, sizeof geobuf, &leidos, nullptr) &&
            leidos >= sizeof(DISK_GEOMETRY) + sizeof(LARGE_INTEGER)) {
            d.capacidad = static_cast<uint64_t>(reinterpret_cast<const DISK_GEOMETRY_EX*>(geobuf)->DiskSize.QuadPart);
        }
        CloseHandle(h);
        discos[n] = d;
    }
    return discos;
}

// Unidades fijas con letra, asignadas al disco físico donde empiezan.
void leer_particiones(std::map<DWORD, Disco>* discos, std::vector<Disco>* sin_disco) {
    wchar_t letras[256] = {};
    const DWORD n = GetLogicalDriveStringsW(255, letras);
    if (n == 0 || n > 255) return;
    for (const wchar_t* raiz = letras; *raiz; raiz += wcslen(raiz) + 1) {
        if (GetDriveTypeW(raiz) != DRIVE_FIXED) continue;
        Particion p;
        p.unidad = utf8(std::wstring(raiz, 2));
        wchar_t etiqueta[MAX_PATH + 1] = {}, sistema[MAX_PATH + 1] = {};
        if (GetVolumeInformationW(raiz, etiqueta, MAX_PATH, nullptr, nullptr, nullptr, sistema, MAX_PATH)) {
            p.etiqueta = utf8(etiqueta);
            p.sistema_archivos = utf8(sistema);
        }
        ULARGE_INTEGER libre_usuario = {}, total = {}, libre = {};
        if (GetDiskFreeSpaceExW(raiz, &libre_usuario, &total, &libre)) {
            p.total = total.QuadPart;
            p.libre = libre.QuadPart > total.QuadPart ? total.QuadPart : libre.QuadPart;
        }
        wchar_t volumen[8];
        swprintf(volumen, 8, L"\\\\.\\%lc:", raiz[0]);
        long disco = -1;
        HANDLE h = CreateFileW(volumen, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            alignas(8) char buf[sizeof(VOLUME_DISK_EXTENTS) + 8 * sizeof(DISK_EXTENT)] = {};
            DWORD leidos = 0;
            if (DeviceIoControl(h, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, nullptr, 0, buf, sizeof buf, &leidos, nullptr)) {
                const auto* ext = reinterpret_cast<const VOLUME_DISK_EXTENTS*>(buf);
                if (ext->NumberOfDiskExtents > 0) disco = static_cast<long>(ext->Extents[0].DiskNumber);
            }
            CloseHandle(h);
        }
        auto it = disco >= 0 ? discos->find(static_cast<DWORD>(disco)) : discos->end();
        if (it != discos->end()) {
            it->second.particiones.push_back(p);
        } else {
            if (sin_disco->empty()) sin_disco->push_back(Disco());
            sin_disco->front().particiones.push_back(p);
        }
    }
}

std::vector<std::string> leer_usuarios() {
    std::vector<std::string> r;
    USER_INFO_1* lista = nullptr;
    DWORD leidos = 0, total = 0, reanudar = 0;
    NET_API_STATUS st;
    do {
        st = NetUserEnum(nullptr, 1, FILTER_NORMAL_ACCOUNT, reinterpret_cast<LPBYTE*>(&lista), MAX_PREFERRED_LENGTH,
                         &leidos, &total, &reanudar);
        if ((st == NERR_Success || st == ERROR_MORE_DATA) && lista != nullptr) {
            for (DWORD i = 0; i < leidos && r.size() < 32; ++i) {
                if ((lista[i].usri1_flags & UF_ACCOUNTDISABLE) == 0 && lista[i].usri1_name != nullptr) {
                    r.push_back(utf8(lista[i].usri1_name));
                }
            }
        }
        if (lista != nullptr) {
            NetApiBufferFree(lista);
            lista = nullptr;
        }
    } while (st == ERROR_MORE_DATA && r.size() < 32);
    return r;
}

// Entrada 054: SMBIOS con GetSystemFirmwareTable (Vista en adelante, sin permisos de administrador).
typedef UINT(WINAPI* GetFirmwareTableFn)(DWORD, DWORD, PVOID, DWORD);

SmbiosSystem leer_smbios() {
    const auto get = reinterpret_cast<GetFirmwareTableFn>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "GetSystemFirmwareTable")));
    const DWORD rsmb = 0x52534D42;  // 'RSMB'
    if (get == nullptr) return SmbiosSystem();
    const UINT size = get(rsmb, 0, nullptr, 0);
    if (size <= 8 || size > 1024 * 1024) return SmbiosSystem();
    std::vector<unsigned char> raw(size);
    if (get(rsmb, 0, raw.data(), size) != size) return SmbiosSystem();
    // RawSMBIOSData: 4 bytes de versión, 4 de longitud y la tabla.
    DWORD length = 0;
    std::memcpy(&length, raw.data() + 4, sizeof length);
    if (length > size - 8) return SmbiosSystem();
    return parseSmbiosSystem(raw.data() + 8, length);
}

std::wstring leer_valor(HKEY key, const wchar_t* valor) {
    wchar_t texto[256] = {};
    DWORD bytes = sizeof texto - sizeof(wchar_t), tipo = 0;
    if (RegQueryValueExW(key, valor, nullptr, &tipo, reinterpret_cast<BYTE*>(texto), &bytes) != ERROR_SUCCESS ||
        (tipo != REG_SZ && tipo != REG_EXPAND_SZ)) {
        return std::wstring();
    }
    return texto;
}

// Programas desinstalables de las dos vistas del registro (32 y 64 bits).
std::string leer_office() {
    std::vector<std::wstring> nombres, versiones;
    const REGSAM vistas[] = {KEY_WOW64_64KEY, KEY_WOW64_32KEY};
    for (REGSAM vista : vistas) {
        HKEY raiz = nullptr;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall", 0,
                          KEY_READ | vista, &raiz) != ERROR_SUCCESS) {
            continue;
        }
        wchar_t sub[256];
        for (DWORD i = 0; i < 4096; ++i) {
            DWORD largo = 256;
            const LONG st = RegEnumKeyExW(raiz, i, sub, &largo, nullptr, nullptr, nullptr, nullptr);
            if (st == ERROR_NO_MORE_ITEMS) break;
            if (st != ERROR_SUCCESS) continue;
            HKEY key = nullptr;
            if (RegOpenKeyExW(raiz, sub, 0, KEY_READ | vista, &key) != ERROR_SUCCESS) continue;
            DWORD componente = 0, bytes = sizeof componente, tipo = 0;
            const bool oculto = RegQueryValueExW(key, L"SystemComponent", nullptr, &tipo,
                                                 reinterpret_cast<BYTE*>(&componente), &bytes) == ERROR_SUCCESS &&
                                tipo == REG_DWORD && componente == 1;
            const std::wstring nombre = leer_valor(key, L"DisplayName");
            if (!oculto && isOfficeProduct(nombre)) {
                nombres.push_back(nombre);
                versiones.push_back(leer_valor(key, L"DisplayVersion"));
            }
            RegCloseKey(key);
        }
        RegCloseKey(raiz);
    }
    return joinOffice(nombres, versiones);
}

}  // namespace

std::string limpiar_ascii(const char* datos, size_t maximo) {
    std::string s;
    for (size_t i = 0; i < maximo && datos[i] != '\0'; ++i) {
        const unsigned char c = static_cast<unsigned char>(datos[i]);
        s.push_back(c >= 0x20 && c < 0x7F ? static_cast<char>(c) : ' ');
    }
    const size_t a = s.find_first_not_of(' ');
    if (a == std::string::npos) return std::string();
    const size_t b = s.find_last_not_of(' ');
    std::string r;
    for (size_t i = a; i <= b; ++i) {
        if (s[i] == ' ' && !r.empty() && r.back() == ' ') continue;  // sin espacios dobles
        r.push_back(s[i]);
    }
    return r.size() > 128 ? r.substr(0, 128) : r;
}

const char* nombre_bus(unsigned long tipo) {
    switch (tipo) {
        case 1: return "SCSI";
        case 3: return "ATA";
        case 6: return "FireWire";
        case 7: return "USB";
        case 8: return "RAID";
        case 9: return "iSCSI";
        case 10: return "SAS";
        case 11: return "SATA";
        case 12: return "SD";
        case 13: return "MMC";
        case 14: return "Virtual";
        case 15: return "Virtual";
        case 16: return "Storage Spaces";
        case 17: return "NVMe";
        default: return "";
    }
}

bool genericSmbiosText(const std::string& text) {
    if (text.empty()) return true;
    std::string lower;
    for (char c : text) lower.push_back(c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c);
    static const char* const relleno[] = {"to be filled", "default string", "system serial", "system sku", "system product",
                                          "not specified", "not applicable", "not available", "none", "n/a", "o.e.m",
                                          "oem", "invalid", "chassis serial", "base board", "type1", "sku", "0123456789",
                                          "123456789", "xxxx"};
    for (const char* r : relleno) {
        if (lower == r || (std::strlen(r) > 4 && lower.find(r) != std::string::npos)) return true;
    }
    return text.find_first_not_of(text[0]) == std::string::npos;  // "00000000", "FFFFFFFF"
}

SmbiosSystem parseSmbiosSystem(const unsigned char* table, size_t size) {
    SmbiosSystem r;
    size_t i = 0;
    while (table != nullptr && i + 4 <= size) {
        const unsigned char type = table[i], length = table[i + 1];
        if (length < 4 || i + length > size) break;
        // Los textos siguen a la parte con formato, terminados en cero; la estructura termina con dos ceros.
        std::vector<std::string> strings;
        size_t j = i + length;
        while (j < size && table[j] != 0) {
            const size_t start = j;
            while (j < size && table[j] != 0) ++j;
            strings.push_back(limpiar_ascii(reinterpret_cast<const char*>(table + start), j - start));
            ++j;
        }
        const size_t next = j + 1 + (strings.empty() ? 1 : 0);
        if (type == 1) {
            auto text = [&](size_t offset) {
                if (offset >= length) return std::string();
                const unsigned index = table[i + offset];
                if (index == 0 || index > strings.size()) return std::string();
                const std::string& s = strings[index - 1];
                return genericSmbiosText(s) ? std::string() : s;
            };
            r.fabricante = text(4);
            r.modelo = text(5);
            r.serie = text(7);
            r.parte = text(0x19);  // SKU Number, SMBIOS 2.4 o posterior
            return r;
        }
        if (type == 127 || next <= i) break;  // fin de la tabla
        i = next;
    }
    return r;
}

bool isOfficeProduct(const std::wstring& displayName) {
    std::wstring n;
    for (wchar_t c : displayName) n.push_back(c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c - L'A' + L'a') : c);
    if (n.rfind(L"microsoft office", 0) != 0 && n.rfind(L"microsoft 365", 0) != 0) return false;
    static const wchar_t* const componentes[] = {
        L"language", L"idioma", L"proof", L"corrección", L"correccion", L"mui", L"update", L"actualización",
        L"click-to-run", L"extensibility", L"licensing", L"viewer", L"visor", L"compatibility", L"web components",
        L"shared", L"compartid", L"component", L"add-in", L"complemento", L"validation", L"live meeting",
        L"interop", L"primary interop", L"runtime", L"tools", L"herramientas", L"outlook connector", L"filter pack",
        L"access database engine", L"personal edition"};
    for (const wchar_t* c : componentes) {
        if (n.find(c) != std::wstring::npos) return false;
    }
    return true;
}

std::string joinOffice(const std::vector<std::wstring>& names, const std::vector<std::wstring>& versions) {
    std::vector<std::string> items;
    for (size_t i = 0; i < names.size(); ++i) {
        std::string item = utf8(names[i]);
        const std::string version = i < versions.size() ? utf8(versions[i]) : std::string();
        if (!version.empty()) item += " (" + version + ")";
        bool repeated = false;
        for (const std::string& e : items) repeated = repeated || e == item;
        if (!repeated && !item.empty()) items.push_back(item);
    }
    std::string r;
    for (const std::string& item : items) {
        const std::string next = r.empty() ? item : r + "; " + item;
        if (next.size() > 255) break;
        r = next;
    }
    return r;
}

std::string utf8(const std::wstring& w) {
    if (w.empty()) return std::string();
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return std::string();
    std::string s(static_cast<size_t>(n), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), static_cast<int>(w.size()), &s[0], n, nullptr, nullptr);
    return s;
}

bool normalizeDeviceName(std::wstring& name) {
    size_t length = 0;
    for (int count = 0; length < name.size() && count < 64; ++count) {
        const wchar_t c = name[length++];
        if (c < 32 || (c >= 0x7f && c <= 0x9f)) return false;
        if (c >= 0xd800 && c <= 0xdbff) {
            if (length == name.size() || name[length] < 0xdc00 || name[length] > 0xdfff) return false;
            ++length;
        } else if (c >= 0xdc00 && c <= 0xdfff) return false;
    }
    name.resize(length);
    return true;
}

std::wstring windowsDeviceName() {
    wchar_t nombre[MAX_COMPUTERNAME_LENGTH + 1] = {};
    DWORD n = MAX_COMPUTERNAME_LENGTH + 1;
    return GetComputerNameW(nombre, &n) ? std::wstring(nombre, n) : std::wstring();
}

bool setDeviceName(std::wstring name) {
    if (!normalizeDeviceName(name)) return false;
    AcquireSRWLockExclusive(&nameLock);
    wcscpy_s(appliedName, name.c_str());
    ReleaseSRWLockExclusive(&nameLock);
    return true;
}

std::string nombre_visible() {
    wchar_t name[129];
    AcquireSRWLockShared(&nameLock);
    wcscpy_s(name, appliedName);
    ReleaseSRWLockShared(&nameLock);
    return utf8(*name ? std::wstring(name) : windowsDeviceName());
}

Inventario leer_inventario() {
    Inventario inv;
    inv.nombre_equipo = nombre_visible();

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
    MEMORYSTATUSEX memory = {};
    memory.dwLength = sizeof memory;
    if (GlobalMemoryStatusEx(&memory)) inv.ram = std::to_string(memory.ullTotalPhys / 1048576ULL) + " MiB";
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE,L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0",0,KEY_READ,&key)==ERROR_SUCCESS) {
        wchar_t model[160] = {};
        DWORD bytes=sizeof model-sizeof(wchar_t), type=0;
        if(RegQueryValueExW(key,L"ProcessorNameString",nullptr,&type,reinterpret_cast<BYTE*>(model),&bytes)==ERROR_SUCCESS && type==REG_SZ)
            inv.cpu=utf8(model);
        RegCloseKey(key);
    }
    inv.cpu += " (" + std::to_string(si.dwNumberOfProcessors) + " CPU)";

    const wchar_t* bios = L"HARDWARE\\DESCRIPTION\\System\\BIOS";  // Windows 7+; en Vista puede faltar
    inv.fabricante = leer_registro(HKEY_LOCAL_MACHINE, bios, L"SystemManufacturer");
    inv.modelo = leer_registro(HKEY_LOCAL_MACHINE, bios, L"SystemProductName");
    // Entrada 054: el firmware no cambia mientras la app está abierta; Office se vuelve a leer cada 15 minutos.
    static SRWLOCK cacheLock = SRWLOCK_INIT;
    static bool smbiosRead = false;
    static SmbiosSystem smbios;
    static std::string office;
    static DWORD officeTick = 0;
    static bool officeRead = false;
    AcquireSRWLockExclusive(&cacheLock);
    if (!smbiosRead) {
        smbios = leer_smbios();
        smbiosRead = true;
    }
    const DWORD now = GetTickCount();
    if (!officeRead || now - officeTick >= 15 * 60 * 1000) {
        office = leer_office();
        officeTick = now;
        officeRead = true;
    }
    inv.serie = smbios.serie;
    inv.parte = smbios.parte;
    inv.office = office;
    if (inv.fabricante.empty()) inv.fabricante = smbios.fabricante.substr(0, 64);  // Vista no tiene la clave BIOS
    if (inv.modelo.empty()) inv.modelo = smbios.modelo;
    ReleaseSRWLockExclusive(&cacheLock);

    wchar_t usuario[257] = {};
    DWORD largo = 257;
    if (GetUserNameW(usuario, &largo)) inv.usuario_actual = utf8(usuario);
    inv.usuarios = leer_usuarios();

    std::map<DWORD, Disco> discos = leer_discos();
    std::vector<Disco> sin_disco;
    leer_particiones(&discos, &sin_disco);
    for (auto& par : discos) {
        if (inv.discos.size() < 15) inv.discos.push_back(par.second);
    }
    for (auto& d : sin_disco) inv.discos.push_back(d);
    for (auto& d : inv.discos) {
        if (d.particiones.size() > 32) d.particiones.resize(32);
    }
    return inv;
}
