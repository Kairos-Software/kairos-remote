// Archivos del portapapeles (057). Sin dependencia de la ventana del gestor.
#pragma once
#include "transfer.h"

namespace clipfiles {
using Paths = std::vector<std::wstring>;

inline bool intercept(bool enabled, uint32_t key, bool control, bool files) {
    return enabled && key == 'V' && control && files;
}

inline Paths readDrop(HDROP drop) {
    Paths paths;
    const UINT count = drop ? DragQueryFileW(drop, 0xffffffff, nullptr, 0) : 0;
    if (count > transfer::maxEntries) return {};
    for (UINT i = 0; i < count; ++i) {
        wchar_t path[MAX_PATH]{};
        const UINT n = DragQueryFileW(drop, i, nullptr, 0);
        if (!n || n >= MAX_PATH || DragQueryFileW(drop, i, path, MAX_PATH) != n) return {};
        paths.emplace_back(path);
    }
    return paths;
}

// DROPFILES seguido de una lista UTF-16 con doble NUL final.
inline std::vector<uint8_t> dropBytes(const Paths& paths) {
    if (paths.empty() || paths.size() > transfer::maxEntries) return {};
    DROPFILES header{};
    header.pFiles = sizeof header;
    header.fWide = TRUE;
    std::vector<uint8_t> bytes(sizeof header);
    std::memcpy(bytes.data(), &header, sizeof header);
    for (const auto& path : paths) {
        if (path.size() <= 3 || !transfer::absolute(path) || transfer::utf8(path).empty()) return {};
        const auto* first = reinterpret_cast<const uint8_t*>(path.c_str());
        bytes.insert(bytes.end(), first, first + (path.size() + 1) * sizeof(wchar_t));
    }
    bytes.resize(bytes.size() + sizeof(wchar_t));
    return bytes;
}

inline std::wstring leaf(const std::wstring& path) {
    return path.substr(path.rfind(L'\\') + 1);
}

inline std::string pack(const Paths& paths, bool names, bool& truncated) {
    std::string data;
    truncated = false;
    for (const auto& path : paths) {
        if (path.size() <= 3 || !transfer::absolute(path)) return {};
        const auto item = transfer::utf8(names ? leaf(path) : path);
        if (item.empty()) return {};
        if (data.size() + !data.empty() + item.size() > 1020) { truncated = true; break; }
        if (!data.empty()) data += '\0';
        data += item;
    }
    return data;
}

// Solo después de kr_msg_decode_file, que valida la lista y cada componente.
inline Paths unpack(const kr_msg_file& m) {
    Paths paths;
    for (size_t start = 0, i = 0; i <= m.size; ++i) {
        if (i < m.size && m.data[i]) continue;
        paths.push_back(transfer::wide(m.data + start, i - start));
        start = i + 1;
    }
    return paths;
}

inline HGLOBAL block(const void* src, size_t bytes) {
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, bytes);
    void* dest = memory ? GlobalLock(memory) : nullptr;
    if (!dest) {
        if (memory) GlobalFree(memory);
        return nullptr;
    }
    std::memcpy(dest, src, bytes);
    GlobalUnlock(memory);
    return memory;
}

inline bool put(HWND owner, const Paths& paths) {
    const auto bytes = dropBytes(paths);
    const DWORD copy = DROPEFFECT_COPY;
    const UINT effect = RegisterClipboardFormatW(L"Preferred DropEffect");
    if (bytes.empty() || !effect || !owner) return false;
    HGLOBAL files = block(bytes.data(), bytes.size()), mode = block(&copy, sizeof copy);
    bool ok = false;
    if (files && mode && OpenClipboard(owner)) {
        if (EmptyClipboard() && SetClipboardData(effect, mode)) {
            mode = nullptr;
            if (SetClipboardData(CF_HDROP, files)) { files = nullptr; ok = true; }
            else EmptyClipboard();
        }
        CloseClipboard();
    }
    if (mode) GlobalFree(mode);
    if (files) GlobalFree(files);
    return ok;
}

// El padre permanece fijado mientras se recorren sus hijos. No seguir uniones ni enlaces.
inline void clean(const std::wstring& folder, unsigned depth = 0) {
    transfer::Handle pin;
    if (depth > 34 || !pin.pin(folder, true)) return;
    WIN32_FIND_DATAW item{};
    const auto search = FindFirstFileW(transfer::join(folder, L"*").c_str(), &item);
    if (search == INVALID_HANDLE_VALUE) return;
    do {
        if (!transfer::validName(item.cFileName) || (item.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) continue;
        const auto path = transfer::join(folder, item.cFileName);
        if (path.size() >= MAX_PATH) continue;
        if (item.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            clean(path, depth + 1);
            RemoveDirectoryW(path.c_str());
        } else DeleteFileW(path.c_str());
    } while (FindNextFileW(search, &item));
    FindClose(search);
}

class Temps {
    transfer::Pins parents;
    std::wstring base;
    std::map<std::wstring, transfer::Handle> owned;
public:
    ~Temps() {
        for (auto& pair : owned) {
            clean(pair.first);
            pair.second.close();
            RemoveDirectoryW(pair.first.c_str());
        }
    }

    std::wstring create() {
        if (owned.size() >= transfer::maxEntries) return {};
        if (base.empty()) {
            wchar_t temp[MAX_PATH]{};
            const auto n = GetTempPathW(MAX_PATH, temp);
            if (!n || n >= MAX_PATH) return {};
            std::wstring path(temp);
            if (path.size() > 3 && path.back() == L'\\') path.pop_back();
            transfer::Pins pins;
            if (!transfer::pinFolder(path, pins)) return {};
            for (auto name : {L"Kairos Remote", L"Portapapeles"}) {
                path = transfer::join(path, name);
                if (path.size() >= MAX_PATH || (!CreateDirectoryW(path.c_str(), nullptr) &&
                    GetLastError() != ERROR_ALREADY_EXISTS) || !transfer::pinFolder(path, pins)) return {};
            }
            base = path;
            parents.swap(pins);
        }
        uint64_t nonce = 0;
        if (kr_random_bytes(reinterpret_cast<uint8_t*>(&nonce), sizeof nonce) != KR_OK) return {};
        const auto path = transfer::join(base, std::to_wstring(nonce));
        if (!transfer::absolute(path) || !CreateDirectoryW(path.c_str(), nullptr)) return {};
        if (!owned[path].pin(path, true)) { owned.erase(path); return {}; }
        return path;
    }

    bool roots(const std::wstring& dir, const Paths& names, Paths& paths, transfer::Pins& pins) const {
        if (!owned.count(dir) || names.empty()) return false;
        for (const auto& name : names) {
            const auto path = transfer::join(dir, name);
            if (!transfer::validName(name) || !transfer::absolute(path)) return false;
            const DWORD attr = GetFileAttributesW(path.c_str());
            auto pin = std::make_unique<transfer::Handle>();
            if (attr == INVALID_FILE_ATTRIBUTES || !pin->pin(path, !!(attr & FILE_ATTRIBUTE_DIRECTORY))) return false;
            pins.push_back(std::move(pin));
            paths.push_back(path);
        }
        return true;
    }
};
}  // namespace clipfiles
