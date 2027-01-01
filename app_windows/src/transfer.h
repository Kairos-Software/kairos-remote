// Transferencia secuencial por sentido. Solo el hilo de archivos toca el disco.
#pragma once

#include "kairos/kairos.h"
#include <windows.h>
#include <bcrypt.h>
#include <shellapi.h>
#pragma warning(push)
#pragma warning(disable:4091)  // typedef sin nombre en shlobj.h del SDK 7.1A
#include <shlobj.h>
#pragma warning(pop)
#include <cwchar>
#include <cstring>
#include <algorithm>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace transfer {
constexpr uint64_t maxTotal = 4ull << 30;
constexpr size_t maxEntries = 4096;

inline std::wstring downloads() {
    PWSTR path = nullptr;
    const HRESULT result = SHGetKnownFolderPath(FOLDERID_Downloads, KF_FLAG_CREATE, nullptr, &path);
    std::wstring root;
    if (SUCCEEDED(result) && path) root = std::wstring(path) + L"\\Kairos Remote";
    CoTaskMemFree(path);
    return root;
}

inline bool validName(const std::wstring& name) {
    if (name.empty() || name.size() > 255 || name.back() == L'.' || name.back() == L' ' ||
        name.find(L"..") != name.npos || name.find_first_of(L"\\/:*?\"<>|") != name.npos) return false;
    for (wchar_t c : name) if (c < 32 || (c >= 0x202a && c <= 0x202e)) return false;
    std::wstring base = name.substr(0, name.find(L'.'));
    while (!base.empty() && base.back() == L' ') base.pop_back();
    for (auto& c : base) if (c >= L'a' && c <= L'z') c = static_cast<wchar_t>(c - 32);
    if (base == L"CON" || base == L"NUL" || base == L"AUX" || base == L"PRN" || base == L"CONIN$" ||
        base == L"CONOUT$" || base == L"CLOCK$") return false;
    return !(base.size() == 4 && (base.compare(0, 3, L"COM") == 0 || base.compare(0, 3, L"LPT") == 0) &&
             std::wcschr(L"0123456789¹²³", base[3]));
}

inline std::wstring uniquePath(const std::wstring& parent, const std::wstring& name, unsigned index, bool folder) {
    std::wstring leaf = name;
    if (index > 1) {
        const auto dot = name.rfind(L'.');
        leaf.insert(folder || !dot || dot == name.npos ? name.size() : dot, L" (" + std::to_wstring(index) + L")");
    }
    return parent + L"\\" + leaf;
}

struct Handle {
    HANDLE value = INVALID_HANDLE_VALUE;
    Handle() = default;
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { close(); }
    void close() {
        if (value != INVALID_HANDLE_VALUE) CloseHandle(value);
        value = INVALID_HANDLE_VALUE;
    }
    bool pin(const std::wstring& path, bool directory) {
        // Abrir el punto de reanálisis en sí y negar cambios de nombre mientras se usa.
        value = CreateFileW(path.c_str(), directory ? FILE_READ_ATTRIBUTES : GENERIC_READ,
                            directory ? FILE_SHARE_READ | FILE_SHARE_WRITE : FILE_SHARE_READ,
                            nullptr, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
        BY_HANDLE_FILE_INFORMATION info{};
        return value != INVALID_HANDLE_VALUE && GetFileInformationByHandle(value, &info) &&
               !(info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) &&
               !!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == directory;
    }
};

#include "file_browser.inc"

struct Digest {
    BCRYPT_ALG_HANDLE provider = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::vector<uint8_t> object;
    ~Digest() {
        if (hash) BCryptDestroyHash(hash);
        if (provider) BCryptCloseAlgorithmProvider(provider, 0);
    }
    bool start() {
        DWORD bytes = 0, used = 0;
        if (BCryptOpenAlgorithmProvider(&provider, BCRYPT_SHA256_ALGORITHM, nullptr, 0) < 0 ||
            BCryptGetProperty(provider, BCRYPT_OBJECT_LENGTH, reinterpret_cast<PUCHAR>(&bytes),
                              sizeof bytes, &used, 0) < 0) return false;
        object.resize(bytes);  // Vista exige que el llamador aporte la memoria.
        return BCryptCreateHash(provider, &hash, object.data(), bytes, nullptr, 0, 0) >= 0;
    }
    bool update(const uint8_t* block, DWORD count) {
        return BCryptHashData(hash, const_cast<PUCHAR>(block), count, 0) >= 0;
    }
    bool finish(uint8_t (&sha)[32]) { return BCryptFinishHash(hash, sha, sizeof sha, 0) >= 0; }
};

struct Entry {
    uint32_t id, parent, size;
    bool directory;
    std::wstring path, name;
};

struct Progress {
    std::wstring name, status;
    uint32_t total = 0, bytes = 0, id = 0;
    ULONGLONG started = 0;
    bool complete = false;
};

struct Stream {
    Handle file;
    Digest digest;
    Progress progress;
    std::wstring parent, temp;
    bool replace = false, directory = false, waiting = false;
    unsigned depth = 0;
    bool finishing = false;
    ULONGLONG last = GetTickCount64();
    ~Stream() {
        file.close();
        if (!temp.empty()) DeleteFileW(temp.c_str());
    }
};

class Endpoint {
    struct Directory {
        std::wstring path;
        Handle pin;
        unsigned depth = 0;
    };
    std::map<uint32_t, Directory> folders;
    std::deque<Entry> queue;
    // Evitar que una carpeta se sustituya por una unión entre el recorrido y la lectura.
    std::vector<std::unique_ptr<Handle>> sourceFolders;
    std::unique_ptr<Stream> tx, rx;
    uint32_t next, lastReceived = 0;
    uint64_t sent = 0, received = 0;
    size_t offered = 0, accepted = 0;
    std::wstring root, legacyRoot;
    std::function<void(const kr_msg_file&)> emit;
    std::function<void(bool, const Progress&)> report;
    std::function<bool()> interrupted;

    bool manager = false, technicianSide = false;
    Request job;
    Pins destinationPins;
    std::function<void(Reply)> publish;
    Listing listing;
    uint32_t listId = 0;
    size_t listIndex = 0;
    bool gotRoot = false;

    void send(uint32_t id, uint32_t op, uint32_t offset = 0, const uint8_t* data = nullptr,
              size_t size = 0, uint32_t parent = 0, const std::wstring& path = {}, uint32_t ticket = 0) {
        const auto wire = utf8(path);
        if (!path.empty() && wire.empty()) return;
        kr_msg_file m{};
        m.id = id;
        m.op = op;
        m.offset = offset;
        m.data = data;
        m.size = size;
        m.parent = parent;
        m.path = reinterpret_cast<const uint8_t*>(wire.data());
        m.path_size = wire.size();
        m.job = ticket;
        emit(m);
    }

    void stop(bool sending, const wchar_t* status, bool success = false, bool notify = true) {
        auto& stream = sending ? tx : rx;
        if (!stream) return;
        jobActivity = GetTickCount64();
        Progress p = stream->progress;
        // En operaciones del gestor el asistido devuelve el motivo en RESULT.
        if (!success && notify && (!job.id || technicianSide)) send(p.id, KR_FILE_CANCEL);
        if (!success && sending) queue.clear();
        if (sending && queue.empty()) sourceFolders.clear();
        stream.reset();
        p.id = 0;
        p.status = status;
        p.complete = success;
        if (!sending || queue.empty()) {
            report(sending, p);
            if (job.id && (sending || !success)) finishJob(success ? L"" : status);
        }
    }

    bool collect(const std::wstring& path, uint32_t parent, unsigned depth) {
        if (depth > 32 || offered >= maxEntries || interrupted() || path.size() >= MAX_PATH) return false;
        const std::wstring name = path.substr(path.find_last_of(L"\\/") + 1);
        if (!validName(name)) return false;
        WIN32_FILE_ATTRIBUTE_DATA attr{};
        if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &attr) ||
            (attr.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) return false;
        const bool dir = (attr.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        const DWORD size = dir ? 0 : attr.nFileSizeLow;
        if ((!dir && attr.nFileSizeHigh) || size > KR_FILE_LIMIT || sent + size > maxTotal) return false;
        const uint32_t id = next;
        next += 2;
        ++offered;
        sent += size;
        queue.push_back({id, parent, size, dir, path, name});
        if (!dir) return true;
        auto pin = std::make_unique<Handle>();
        if (!pin->pin(path, true)) return false;
        sourceFolders.push_back(std::move(pin));
        WIN32_FIND_DATAW item{};
        HANDLE search = FindFirstFileW((path + L"\\*").c_str(), &item);
        if (search == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
        bool ok = true;
        do {
            const std::wstring child = item.cFileName;
            if (child == L"." || child == L"..") continue;
            if (!collect(path + L"\\" + child, id, depth + 1)) { ok = false; break; }
        } while (FindNextFileW(search, &item));
        ok = ok && GetLastError() == ERROR_NO_MORE_FILES;
        FindClose(search);
        return ok;
    }

    void begin() {
        if (queue.empty()) return;
        const auto& e = queue.front();
        tx = std::make_unique<Stream>();
        tx->progress = {e.name, L"Enviando", e.size, 0, e.id, tx->last};
        char name[1020];
        const int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, e.name.data(),
                                          static_cast<int>(e.name.size()), name, sizeof name, nullptr, nullptr);
        LARGE_INTEGER size{};
        if (!n || (!e.directory && (!tx->file.pin(e.path, false) || !GetFileSizeEx(tx->file.value, &size) ||
            size.QuadPart != e.size || !tx->digest.start()))) {
            stop(true, L"No se pudo leer el archivo", false, false);
            return;
        }
        tx->finishing = e.directory;
        send(e.id, e.directory ? KR_FILE_DIR : KR_FILE_BEGIN, e.size, reinterpret_cast<uint8_t*>(name),
             static_cast<size_t>(n), e.parent, job.id && technicianSide && !e.parent ? job.name : L"", job.id);
        queue.pop_front();
        report(true, tx->progress);
    }

    bool advance(const kr_msg_file& m) {
        auto& p = tx->progress;
        if (m.op == KR_FILE_DONE && m.job && m.job == job.id && m.offset == KR_FILE_SKIP && !p.bytes) {
            // El recorrido es en profundidad. Descartar también los hijos de una carpeta omitida.
            std::map<uint32_t, bool> skipped{{m.id, true}};
            while (!queue.empty() && skipped.count(queue.front().parent)) {
                skipped.emplace(queue.front().id, true);
                queue.pop_front();
            }
            stop(true, L"Omitido", true);
            begin();
            return true;
        }
        if (tx->finishing) {
            if (m.op != KR_FILE_DONE || m.job) return false;
            stop(true, L"Envío confirmado", true);
            begin();
            return true;
        }
        if (m.op != KR_FILE_ACK || m.offset != p.bytes) return false;
        tx->last = GetTickCount64();
        if (p.bytes == p.total) {
            uint8_t sha[32];
            if (!tx->digest.finish(sha)) return false;
            tx->finishing = true;
            send(p.id, KR_FILE_END, 0, sha, sizeof sha);
        } else {
            uint8_t block[KR_FILE_BLOCK];
            DWORD count = std::min<uint32_t>(KR_FILE_BLOCK, p.total - p.bytes), read = 0;
            if (!ReadFile(tx->file.value, block, count, &read, nullptr) || read != count ||
                !tx->digest.update(block, read)) return false;
            send(p.id, KR_FILE_DATA, p.bytes, block, read);
            p.bytes += read;
            report(true, p);
        }
        return true;
    }

    bool openIncoming(const kr_msg_file& m) {
        wchar_t leaf[256]{};
        if (m.id <= lastReceived || accepted >= maxEntries || received + m.offset > maxTotal ||
            !MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, reinterpret_cast<const char*>(m.data),
                                 static_cast<int>(m.size), leaf, 255) || !validName(leaf)) return false;
        lastReceived = m.id;
        ++accepted;
        received += m.offset;
        if (job.id && !m.parent) {
            if (gotRoot || !job.id || m.job != job.id) return false;
            if (technicianSide && job.path.substr(job.path.rfind(L'\\') + 1) != leaf) return false;
            gotRoot = true;
            root = job.name;
            if (!pinFolder(root, destinationPins)) return false;
            folders[0].path = root;
        }
        if (folders.empty()) {
            if (root.empty()) root = downloads();
            if (root.empty() || (!CreateDirectoryW(root.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS))
                return false;
            auto& base = folders[0];
            if (!base.pin.pin(root, true)) { folders.clear(); return false; }
            base.path = root;
        }
        auto it = folders.find(m.parent);
        if (it == folders.end() || it->second.depth > 32) return false;
        const auto& parent = it->second.path;
        rx->parent = parent;
        rx->progress = {leaf, L"Recibiendo", m.offset, 0, m.id, rx->last};
        if (join(parent, leaf).size() >= MAX_PATH) return false;
        rx->directory = m.op == KR_FILE_DIR;
        rx->depth = it->second.depth + 1;
        if (job.id) {
            const auto attr = GetFileAttributesW(join(parent, leaf).c_str());
            if (attr != INVALID_FILE_ATTRIBUTES) {
                if (attr & FILE_ATTRIBUTE_REPARSE_POINT) return false;
                rx->waiting = true;
                if (technicianSide) publish({m.id, KR_FILE_CONFLICT, leaf, {}});
                else send(m.id, KR_FILE_CONFLICT, 0, m.data, m.size);
                return true;
            }
            if (GetLastError() != ERROR_FILE_NOT_FOUND) return false;
        }
        return startIncoming(0);
    }

    bool startIncoming(uint32_t choice) {
        auto& progress = rx->progress;
        const auto id = progress.id;
        const auto& parent = rx->parent;
        rx->waiting = false;
        rx->last = progress.started = GetTickCount64();
        if (choice == KR_FILE_SKIP) {
            send(id, KR_FILE_DONE, KR_FILE_SKIP, nullptr, 0, 0, {}, job.id);
            stop(false, L"Omitido", true);
            return true;
        }
        if (choice == KR_FILE_KEEP) {
            const auto original = progress.name;
            const auto dot = original.rfind(L'.');
            const auto split = rx->directory || !dot || dot == original.npos ? original.size() : dot;
            for (unsigned i = 1; i <= maxEntries; ++i) {
                auto candidate = original;
                candidate.insert(split, L" (" + std::to_wstring(i) + L")");
                const auto target = join(parent, candidate);
                if (!validName(candidate) || target.size() >= MAX_PATH) return false;
                if (GetFileAttributesW(target.c_str()) == INVALID_FILE_ATTRIBUTES) {
                    if (GetLastError() != ERROR_FILE_NOT_FOUND) return false;
                    progress.name = candidate;
                    break;
                }
            }
            if (progress.name == original) return false;
        }
        rx->replace = choice == KR_FILE_REPLACE;
        const auto leaf = progress.name;
        if (rx->directory) {
            for (unsigned i = 1; i <= maxEntries; ++i) {
                const auto path = job.id ? join(parent, leaf) : uniquePath(parent, leaf, i, true);
                if (CreateDirectoryW(path.c_str(), nullptr) || (rx->replace && GetLastError() == ERROR_ALREADY_EXISTS)) {
                    auto& dir = folders[id];
                    if (!dir.pin.pin(path, true)) { folders.erase(id); return false; }
                    dir.path = path;
                    dir.depth = rx->depth;
                    send(id, KR_FILE_DONE);
                    stop(false, L"Carpeta recibida", true);
                    return true;
                }
                if (job.id || GetLastError() != ERROR_ALREADY_EXISTS) return false;
            }
            return false;
        }
        uint64_t nonce = 0;
        if (!rx->digest.start() || kr_random_bytes(reinterpret_cast<uint8_t*>(&nonce), sizeof nonce) != KR_OK)
            return false;
        const auto path = join(parent, L"kr-" + std::to_wstring(nonce) + L".part");
        rx->file.value = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW,
                                     FILE_ATTRIBUTE_NORMAL, nullptr);
        if (rx->file.value == INVALID_HANDLE_VALUE) return false;
        rx->temp = path;
        report(false, rx->progress);
        send(id, KR_FILE_ACK);
        return true;
    }

    bool receive(const kr_msg_file& m) {
        auto& p = rx->progress;
        rx->last = GetTickCount64();
        if (m.op == KR_FILE_DATA) {
            DWORD written = 0;
            if (m.offset != p.bytes || m.size > p.total - p.bytes ||
                !WriteFile(rx->file.value, m.data, static_cast<DWORD>(m.size), &written, nullptr) ||
                written != m.size || !rx->digest.update(m.data, written)) return false;
            p.bytes += written;
            report(false, p);
            send(p.id, KR_FILE_ACK, p.bytes);
            return true;
        }
        uint8_t sha[32];
        if (m.op != KR_FILE_END || p.total != p.bytes || !rx->digest.finish(sha) ||
            std::memcmp(sha, m.data, sizeof sha) || !FlushFileBuffers(rx->file.value)) return false;
        rx->file.close();
        if (job.id) {
            const auto path = join(rx->parent, p.name);
            if (rx->replace) {
                const DWORD attr = GetFileAttributesW(path.c_str());
                if (attr == INVALID_FILE_ATTRIBUTES || (attr & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT)))
                    return false;
            }
            if (!MoveFileExW(rx->temp.c_str(), path.c_str(), rx->replace ? MOVEFILE_REPLACE_EXISTING : 0)) return false;
            rx->temp.clear();
            send(p.id, KR_FILE_DONE);
            stop(false, L"Archivo recibido y verificado", true);
            return true;
        }
        for (unsigned i = 1; i <= maxEntries; ++i) {
            const auto path = uniquePath(rx->parent, p.name, i, false);
            // MoveFile no reemplaza destinos, tampoco si aparecen después de elegir el nombre.
            if (MoveFileW(rx->temp.c_str(), path.c_str())) {
                rx->temp.clear();
                p.name = path.substr(rx->parent.size() + 1);
                send(p.id, KR_FILE_DONE);
                stop(false, L"Archivo recibido y verificado", true);
                return true;
            }
            const DWORD error = GetLastError();
            if (error != ERROR_ALREADY_EXISTS && error != ERROR_FILE_EXISTS) return false;
        }
        return false;
    }

#include "file_manager.inc"

public:
    Endpoint(bool technician, std::wstring destination, std::function<void(const kr_msg_file&)> output,
             std::function<void(bool, const Progress&)> update, std::function<bool()> cancel)
        : next(technician ? 1u : 2u), root(destination), legacyRoot(std::move(destination)), emit(std::move(output)),
          report(std::move(update)), interrupted(std::move(cancel)), technicianSide(technician) {}

    bool busy() const { return job.id || tx || rx || listId || actionId; }
    bool managedCopy() const { return job.id != 0; }

    void submit(const std::vector<std::wstring>& paths) {
        if (tx || paths.empty()) return;
        const auto previous = sent;
        const auto count = offered;
        for (const auto& path : paths) {
            if ((job.id && (!absolute(path) || !pinFolder(parentOf(path), sourceFolders))) || !collect(path, 0, 0)) {
                queue.clear();
                sourceFolders.clear();
                sent = previous;
                offered = count;
                report(true, {L"", interrupted() ? L"Envío cancelado" : L"Ruta no válida, inaccesible o fuera de límite"});
                if (job.id) finishJob(L"Ruta inaccesible, inválida o fuera de límite");
                return;
            }
        }
        if (interrupted()) {
            queue.clear();
            sourceFolders.clear();
            report(true, {L"", L"Envío cancelado"});
            if (job.id) finishJob(L"Envío cancelado");
            return;
        }
        begin();
    }

    // Solo recibe mensajes que pasaron kr_msg_decode_file y pertenecen a esta sesión.
    void handle(const kr_msg_file& m) {
        if (m.op >= KR_FILE_LIST) {
            if (manager) control(m);
            return;
        }
        if (!manager && (m.job || m.path_size)) return;
        if (manager && (job.id || m.job) && (m.op == KR_FILE_BEGIN || m.op == KR_FILE_DIR)) {
            if (!m.job || !!(m.id & 1) == technicianSide || rx || tx) { send(m.id, KR_FILE_CANCEL); return; }
            if (!technicianSide && !m.parent && !job.id) {
                folders.clear();
                job = {m.job, KR_FILE_BEGIN, true, {}, wide(m.path, m.path_size)};
            }
            if (!job.id || job.id != m.job || (technicianSide && job.op != KR_FILE_GET)) {
                send(m.id, KR_FILE_CANCEL);
                return;
            }
        }
        const bool sending = (m.id & 1) == (next & 1);
        auto& stream = sending ? tx : rx;
        if (m.op == KR_FILE_CANCEL) {
            if (stream && stream->progress.id == m.id) stop(sending, L"Cancelado por el otro equipo", false, false);
            return;
        }
        if (sending) {
            if (tx && tx->progress.id == m.id && (tx->waiting || !advance(m))) stop(true, L"Falló el envío");
        } else if (rx && rx->progress.id == m.id) {
            if (rx->waiting || !receive(m)) stop(false, L"Error de escritura, orden o SHA-256");
        } else if (!rx && (m.op == KR_FILE_BEGIN || m.op == KR_FILE_DIR)) {
            rx = std::make_unique<Stream>();
            rx->progress.id = m.id;
            if (!openIncoming(m)) stop(false, L"Nombre, destino o tamaño no válido");
        } else send(m.id, KR_FILE_CANCEL);
    }

    void cancel(bool sending, uint32_t id) {
        auto& stream = sending ? tx : rx;
        if (stream && (stream->progress.id == id || (sending && id == UINT32_MAX))) stop(sending, L"Transferencia cancelada");
    }

    void checkTimeout() {
        if (listId && GetTickCount64() - listActivity > 30000) {
            if (technicianSide) publish({listId, KR_FILE_LIST, L"Tiempo de espera agotado", {}});
            listing = {};
            listId = 0;
        }
        if (job.id && !tx && !rx && GetTickCount64() - jobActivity > 30000) finishJob(L"Tiempo de espera agotado");
        for (bool sending : {false, true}) {
            auto& stream = sending ? tx : rx;
            if (stream && GetTickCount64() - stream->last > ((stream->waiting || (job.id && sending && !stream->progress.bytes)) ? 180000u : 30000u)) stop(sending, L"Tiempo de espera agotado");
        }
    }
};
}  // namespace transfer
