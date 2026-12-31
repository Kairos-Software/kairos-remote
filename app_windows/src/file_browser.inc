// Incluido dentro de transfer. Todo el acceso al disco sucede en file_worker.
using Pins = std::vector<std::unique_ptr<Handle>>;

inline std::wstring join(const std::wstring& base, const std::wstring& name) {
    return base + (base.empty() || base.back() == L'\\' ? L"" : L"\\") + name;
}
inline std::wstring parentOf(const std::wstring& path) {
    const auto pos = path.rfind(L'\\');
    if (path.size() <= 3 || pos == path.npos) return {};
    return path.substr(0, pos == 2 ? 3 : pos);
}
inline bool absolute(const std::wstring& path) {
    if (path.size() < 3 || path.size() >= MAX_PATH || path[1] != ':' || path[2] != '\\' ||
        !((path[0] >= 'A' && path[0] <= 'Z') || (path[0] >= 'a' && path[0] <= 'z'))) return false;
    for (size_t start = 3; path.size() > 3;) {
        const auto end = path.find(L'\\', start);
        if (!validName(path.substr(start, end - start))) return false;
        if (end == path.npos) break;
        start = end + 1;
    }
    return true;
}
inline bool pinFolder(const std::wstring& path, Pins& pins) {
    if (!absolute(path)) return false;
    size_t end = 3;
    for (;;) {
        auto h = std::make_unique<Handle>();
        if (!h->pin(path.substr(0, end), true)) return false;
        pins.push_back(std::move(h));
        if (end == path.size() || end == path.npos) return true;
        end = path.find(L'\\', end == 3 ? 3 : end + 1);
    }
}
inline std::string utf8(const std::wstring& text) {
    char bytes[1040];
    if (text.size() >= MAX_PATH) return {};
    const int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, text.data(), static_cast<int>(text.size()),
                                      bytes, sizeof bytes, nullptr, nullptr);
    return std::string(bytes, static_cast<size_t>(n));
}
inline std::wstring wide(const uint8_t* data, size_t size) {
    if (!size || size > 1036) return {};
    wchar_t text[MAX_PATH];
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, reinterpret_cast<const char*>(data),
                                      static_cast<int>(size), text, MAX_PATH - 1);
    return std::wstring(text, static_cast<size_t>(n));
}
enum Kind : uint8_t { File, Folder, Fixed, Removable, Network, Shortcut };
struct Row {
    Kind kind;
    std::wstring name, path;
    uint64_t size = 0, modified = 0;
};
struct Listing {
    std::vector<Row> rows;
    bool clipped = false, finished = false;
};
struct Request {
    uint32_t id = 0, op = 0;
    bool remote = false;
    std::wstring path, name; // en una transferencia, name identifica la carpeta de destino
    uint32_t choice = 0, batch = 0;
};
struct Reply {
    uint32_t id = 0, op = 0;
    std::wstring error;
    Listing listing;
};
inline void roots(Listing& list) {
    const DWORD mask = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) if (mask & (1u << i)) {
        std::wstring path = L"A:\\";
        path[0] = static_cast<wchar_t>('A' + i);
        const auto type = GetDriveTypeW(path.c_str());
        if (type != DRIVE_FIXED && type != DRIVE_REMOVABLE && type != DRIVE_REMOTE) continue;
        wchar_t label[MAX_PATH]{};
        GetVolumeInformationW(path.c_str(), label, MAX_PATH, nullptr, nullptr, nullptr, nullptr, 0);
        std::wstring name = path;
        if (*label) name += std::wstring(L"  ") + label;
        list.rows.push_back({type == DRIVE_FIXED ? Fixed : type == DRIVE_REMOTE ? Network : Removable,
                            name, path});
    }
    auto add = [&](const wchar_t* title, const wchar_t* path) {
        if (path && absolute(path)) list.rows.push_back({Shortcut, title, path});
    };
    wchar_t path[MAX_PATH]{};
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_DESKTOPDIRECTORY, nullptr, 0, path))) add(L"Escritorio", path);
    if (SUCCEEDED(SHGetFolderPathW(nullptr, CSIDL_PERSONAL, nullptr, 0, path))) add(L"Documentos", path);
    PWSTR folder = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Downloads, 0, nullptr, &folder))) add(L"Descargas", folder);
    CoTaskMemFree(folder);
}

inline std::wstring browse(const std::wstring& path, Listing& list) {
    list = {};
    if (path.empty()) { roots(list); return {}; }
    Pins pins;
    if (!pinFolder(path, pins)) return L"Carpeta inaccesible o con punto de reanálisis";
    WIN32_FIND_DATAW item{};
    HANDLE search = FindFirstFileW(join(path, L"*").c_str(), &item);
    if (search == INVALID_HANDLE_VALUE)
        return GetLastError() == ERROR_FILE_NOT_FOUND ? L"" : L"No se pudo leer la carpeta";
    do {
        const std::wstring name = item.cFileName;
        if (!validName(name) || (item.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) ||
            join(path, name).size() >= MAX_PATH || utf8(name).empty()) continue;
        if (list.rows.size() == KR_FILE_ROWS) { list.clipped = true; break; }
        const bool dir = (item.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        const auto& time = item.ftLastWriteTime;
        list.rows.push_back({dir ? Folder : File, name, {},
             dir ? 0 : (uint64_t(item.nFileSizeHigh) << 32) | item.nFileSizeLow,
             (uint64_t(time.dwHighDateTime) << 32) | time.dwLowDateTime});
    } while (FindNextFileW(search, &item));
    const bool ok = list.clipped || GetLastError() == ERROR_NO_MORE_FILES;
    FindClose(search);
    return ok ? L"" : L"Lectura interrumpida";
}

inline std::wstring change(uint32_t op, const std::wstring& path, const std::wstring& name) {
    Pins pins;
    const auto parent = op == KR_FILE_MKDIR ? path : parentOf(path);
    if (!absolute(path) || !pinFolder(parent, pins)) return L"Ruta inaccesible o no válida";
    if (op != KR_FILE_TRASH && (!validName(name) || join(parent, name).size() >= MAX_PATH))
        return L"Nombre no válido";
    if (op == KR_FILE_MKDIR) {
        if (CreateDirectoryW(join(path, name).c_str(), nullptr)) return {};
    } else {
        const DWORD attr = GetFileAttributesW(path.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES || (attr & FILE_ATTRIBUTE_REPARSE_POINT))
            return L"Elemento inaccesible o con punto de reanálisis";
        if (op == KR_FILE_RENAME) {
            if (MoveFileW(path.c_str(), join(parent, name).c_str())) return {};
        } else if (op == KR_FILE_TRASH) {
            const auto root = path.substr(0, 3);
            SHQUERYRBINFO bin{};
            bin.cbSize = sizeof bin;
            if (GetDriveTypeW(root.c_str()) != DRIVE_FIXED || FAILED(SHQueryRecycleBinW(root.c_str(), &bin)))
                return L"Papelera no disponible en esta unidad";
            std::wstring source = path;
            source.push_back(0); // pFrom es una lista con doble terminador
            SHFILEOPSTRUCTW operation{};
            operation.wFunc = FO_DELETE;
            operation.pFrom = source.c_str();
            operation.fFlags = FOF_ALLOWUNDO | FOF_NOCONFIRMATION | FOF_NOERRORUI | FOF_SILENT |
                               FOF_NOCONFIRMMKDIR | FOF_NO_CONNECTED_ELEMENTS;
            if (!SHFileOperationW(&operation) && !operation.fAnyOperationsAborted) return {};
            return L"No se pudo enviar a la Papelera";
        } else return L"Operación no válida";
    }
    const auto error = GetLastError();
    if (error == ERROR_ALREADY_EXISTS || error == ERROR_FILE_EXISTS) return L"Ya existe ese nombre";
    if (error == ERROR_ACCESS_DENIED) return L"Acceso denegado";
    return L"Error de Windows " + std::to_wstring(error);
}

// Registros completos en orden de red. NEXT confirma el primer índice aún no recibido.
inline std::vector<uint8_t> page(const Listing& list, size_t& index) {
    std::vector<uint8_t> data(1);
    auto put = [&](uint64_t value, unsigned n) {
        while (n) data.push_back(static_cast<uint8_t>(value >> (8 * --n)));
    };
    while (index < list.rows.size()) {
        const auto& row = list.rows[index];
        auto name = utf8(row.name), path = utf8(row.path);
        if (data.size() + 21 + name.size() + path.size() > KR_FILE_BLOCK) break;
        put(row.kind, 1);
        put(row.size, 8);
        put(row.modified, 8);
        put(name.size(), 2);
        put(path.size(), 2);
        data.insert(data.end(), name.begin(), name.end());
        data.insert(data.end(), path.begin(), path.end());
        ++index;
    }
    if (index == list.rows.size()) data[0] = list.clipped ? 3 : 1;
    return data;
}

// Solo después de kr_msg_decode_file, que comprueba las longitudes y el formato de cada fila.
inline bool appendPage(Listing& list, const kr_msg_file& m, bool root) {
    if (list.finished || m.offset != list.rows.size() || !m.size) return false;
    size_t pos = 1;
    auto get = [&](unsigned n) {
        uint64_t value = 0;
        while (n--) value = (value << 8) | m.data[pos++];
        return value;
    };
    while (pos < m.size) {
        if (m.size - pos < 21 || list.rows.size() >= KR_FILE_ROWS) return false;
        Row row{};
        row.kind = static_cast<Kind>(get(1));
        row.size = get(8);
        row.modified = get(8);
        const auto name = static_cast<size_t>(get(2)), path = static_cast<size_t>(get(2));
        if (name + path > m.size - pos || root != (row.kind >= Fixed)) return false;
        row.name = wide(m.data + pos, name);
        pos += name;
        row.path = wide(m.data + pos, path);
        pos += path;
        if (row.name.empty() || (root ? !absolute(row.path) : !validName(row.name))) return false;
        for (auto ch : row.name) if (ch < 32 || (ch >= 0x202a && ch <= 0x202e)) return false;
        list.rows.push_back(std::move(row));
    }
    list.finished = (m.data[0] & 1) != 0;
    list.clipped = (m.data[0] & 2) != 0;
    return true;
}
