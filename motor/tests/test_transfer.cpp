// Dos extremos conectados por mensajes nanopb reales, solo dentro de una carpeta temporal propia.
#include "sesion.h"
#include "clipfiles.h"
#include <cstdio>
#include <winioctl.h>
#include <cstdlib>

#define CHECK(c) do { if (!(c)) { std::printf("FALLA en %d: %s, Windows %lu\n", __LINE__, #c, GetLastError()); std::exit(1); } } while (0)

namespace {
void names() {
    for (auto bad : {L"", L"..", L"../x", L"x\\y", L"x/y", L"C:x", L"x..y", L"tmp.", L"a ", L"con",
                     L"PRN.txt", L"aux .dat", L"nul", L"Lpt1", L"com9.exe", L"COM¹", L"CONOUT$", L"lpt².x",
                     L"foo?", L"*", L"a\n", L"<x>", L"q|w", L"a\"b", L"abc\u202e.exe"})
        CHECK(!transfer::validName(bad));
    CHECK(transfer::validName(L"Informe № 5.txt") && transfer::validName(L".gitignore"));
    CHECK(!transfer::validName(std::wstring(256, L'x')));
    EstadoSesion state;
    state.permisos = 15;
    state.features = KR_FEATURES_KNOWN;
    CHECK(!files_allowed(state) && !chat_allowed(state));
    state.rol = Rol::Viendo;
    CHECK(files_allowed(state) && chat_allowed(state));
    state.permisos = 7;
    CHECK(!files_allowed(state) && chat_allowed(state));
    state.permisos = 15;
    state.features = KR_FEATURE_FLOW;
    CHECK(!files_allowed(state) && !chat_allowed(state));
}

void create(const std::wstring& path, const std::string& text) {
    transfer::Handle h;
    h.value = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD used = 0;
    CHECK(h.value != INVALID_HANDLE_VALUE && WriteFile(h.value, text.data(), static_cast<DWORD>(text.size()),
                                                       &used, nullptr) && used == text.size());
}

void verify(const std::wstring& path, const std::string& text) {
    transfer::Handle h;
    CHECK(h.pin(path, false));
    std::vector<char> buf(text.size() + 1);
    DWORD used = 0;
    CHECK(ReadFile(h.value, buf.data(), static_cast<DWORD>(buf.size()), &used, nullptr));
    CHECK(std::string(buf.data(), used) == text);
}

using Wire = std::deque<std::vector<uint8_t>>;
auto writeTo(Wire& wire) {
    return [&wire](kr_msg_file m) {
        m.session_id[0] = 1;
        std::vector<uint8_t> bytes(KR_MAX_FILE_PAYLOAD);
        size_t n = 0;
        CHECK(kr_msg_encode_file(&m, bytes.data(), bytes.size(), &n) == KR_OK);
        bytes.resize(n);
        wire.push_back(std::move(bytes));
    };
}

void deliver(Wire& wire, transfer::Endpoint& peer, uint32_t damage = 0) {
    CHECK(wire.size() == 1);
    auto bytes = std::move(wire.front());
    wire.pop_front();
    kr_msg_file m{};
    CHECK(kr_msg_decode_file(bytes.data(), bytes.size(), &m) == KR_OK);
    if (m.op == KR_FILE_DATA && damage == KR_FILE_DATA) ++m.offset;
    if (m.op == KR_FILE_END && damage == KR_FILE_END) bytes.back() ^= 1;
    peer.handle(m);
}

void exchange(const std::wstring& source, const std::wstring& dest, uint32_t damage) {
    Wire toA, toB;
    transfer::Progress sent, received;
    auto update = [&](bool sending, const transfer::Progress& p) { (sending ? sent : received) = p; };
    transfer::Endpoint a(true, L"", writeTo(toB), update, [] { return false; });
    transfer::Endpoint b(false, dest, writeTo(toA), update, [] { return false; });
    a.submit({source});
    unsigned rounds = 0;
    while (!toB.empty()) {
        CHECK(++rounds < 40);
        deliver(toB, b, damage);
        if (damage == KR_FILE_CANCEL && received.id) {
            b.cancel(false, received.id);
            toA.pop_front();  // acuse que ya estaba en tránsito
        }
        deliver(toA, a);
    }
    CHECK(!sent.id && !received.id && sent.complete == !damage && received.complete == !damage);
    CHECK(rounds > 0);
}
// Unión NTFS creada y retirada exclusivamente en la carpeta temporal de la prueba.
void junctionTest(const std::wstring& root, const std::wstring& target) {
    const auto path = transfer::join(root, L"union");
    CHECK(CreateDirectoryW(path.c_str(), nullptr));
    transfer::Handle link;
    link.value = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
                             FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    CHECK(link.value != INVALID_HANDLE_VALUE);
    struct Mount {
        DWORD tag;
        WORD length, reserved, offset, bytes, printOffset, printBytes;
        wchar_t names[MAX_PATH + 8];
    } mount{};
    const auto nt = L"\\??\\" + target;
    mount.tag = IO_REPARSE_TAG_MOUNT_POINT;
    mount.bytes = static_cast<WORD>(nt.size() * sizeof(wchar_t));
    mount.printOffset = mount.bytes + 2;
    mount.length = mount.bytes + 12;
    std::memcpy(mount.names, nt.data(), mount.bytes);
    DWORD used = 0;
    CHECK(DeviceIoControl(link.value, FSCTL_SET_REPARSE_POINT, &mount, mount.length + 8,
                          nullptr, 0, &used, nullptr));
    link.close();
    transfer::Listing list;
    CHECK(!transfer::browse(path, list).empty());
    CHECK(!transfer::change(KR_FILE_MKDIR, path, L"bloqueada").empty());
    CHECK(!transfer::change(KR_FILE_RENAME, path, L"otro").empty());
    CHECK(!transfer::change(KR_FILE_TRASH, path, {}).empty());
    CHECK(GetFileAttributesW(transfer::join(target, L"bloqueada").c_str()) == INVALID_FILE_ATTRIBUTES);
    CHECK(RemoveDirectoryW(path.c_str()));
}

void managerTests(const std::wstring& root, const std::wstring& source, const std::wstring& dest,
                  const std::string& data) {
    using namespace transfer;
    CHECK(!absolute(L"C:\\..\\a") && !absolute(L"C:\\con") && !absolute(L"tmp") && absolute(root));
    CHECK(!change(KR_FILE_MKDIR, root, L"NUL").empty());
    Pins pins;
    CHECK(!pinFolder(source, pins));
    pins.clear();
    EstadoSesion state;
    state.rol = Rol::Compartiendo;
    state.permisos = 15;
    state.features = KR_FEATURE_FILES;
    kr_msg_file msg{};
    msg.op = KR_FILE_LIST;
    CHECK(!file_frame_allowed(state, msg));
    state.features |= KR_FEATURE_FILEMANAGER;
    CHECK(file_frame_allowed(state, msg));
    state.rol = Rol::Viendo;
    CHECK(!file_frame_allowed(state, msg));
    msg.op = KR_FILE_PAGE;
    CHECK(file_frame_allowed(state, msg));
    state.permisos = 7;
    CHECK(!file_frame_allowed(state, msg));

    Listing list, received;
    for (int i = 0; i < 3000; ++i) list.rows.push_back({File, L"Datos " + std::to_wstring(i), {}, 123, 456});
    list.clipped = true;
    size_t index = 0;
    while (index < list.rows.size()) {
        msg.offset = static_cast<uint32_t>(index);
        const auto bytes = page(list, index);
        CHECK(bytes.size() <= KR_FILE_BLOCK && index > msg.offset);
        msg.data = bytes.data();
        msg.size = bytes.size();
        msg.id = 1;
        Wire wire;
        writeTo(wire)(msg);
        CHECK(appendPage(received, msg, false));
        CHECK(!appendPage(received, msg, false));
        Listing truncated;
        msg.offset = 0;
        --msg.size;
        CHECK(!appendPage(truncated, msg, false));
    }
    CHECK(received.finished && received.clipped && received.rows.size() == 3000 && received.rows[123].modified == 456);
    Wire toA, toB;
    std::deque<Reply> output;
    auto progress = [](bool, const Progress&) {};
    Endpoint a(true, L"", writeTo(toB), progress, [] { return false; });
    Endpoint b(false, L"", writeTo(toA), progress, [] { return false; });
    a.enableManager([&](Reply r) { output.push_back(std::move(r)); });
    b.enableManager([](Reply) { CHECK(false); });
    auto run = [&](Request request, uint32_t choice = 0) {
        a.request(request);
        for (int i = 0; i < 100; ++i) {
            if (!output.empty() && output.front().op == KR_FILE_CONFLICT) {
                CHECK(choice);
                a.request({output.front().id, KR_FILE_CHOICE, false, {}, {}, choice});
                output.pop_front();
            }
            if (toA.empty() && toB.empty()) break;
            auto& wire = toB.empty() ? toA : toB;
            auto& peer = toB.empty() ? a : b;
            kr_msg_file m{};
            CHECK(kr_msg_decode_file(wire.front().data(), wire.front().size(), &m) == KR_OK);
            peer.handle(m);
            wire.pop_front();
        }
        CHECK(output.size() == 1 && output.front().id == request.id);
        Reply reply = std::move(output.front());
        output.pop_front();
        return reply;
    };
    // Cancelar mientras se espera la decisión conserva el original y permite continuar.
    a.request({50, KR_FILE_BEGIN, true, source, dest});
    deliver(toB, b);
    deliver(toA, a);
    CHECK(output.size() == 1 && output.front().op == KR_FILE_CONFLICT);
    output.clear();
    const auto cancelled = run({50, KR_FILE_RELEASE, false, {}, {}});
    CHECK(!cancelled.error.empty());
    verify(join(dest, L"ñ.txt"), "original");
    CHECK(run({1, KR_FILE_LIST, true, dest, {}}).listing.rows.size() == 1);
    CHECK(run({2, KR_FILE_MKDIR, true, dest, L"prueba"}).error.empty());
    CHECK(run({3, KR_FILE_RENAME, true, join(dest, L"prueba"), L"nueva"}).error.empty());
    CHECK(!run({4, KR_FILE_MKDIR, true, dest, L"nueva"}).error.empty());
    CHECK(run({5, KR_FILE_BEGIN, true, source, dest}, KR_FILE_SKIP).error.empty());
    verify(join(dest, L"ñ.txt"), "original");
    CHECK(run({6, KR_FILE_BEGIN, true, source, dest}, KR_FILE_KEEP).error.empty());
    verify(join(dest, L"ñ (1).txt"), data);
    CHECK(run({7, KR_FILE_BEGIN, true, source, dest}, KR_FILE_REPLACE).error.empty());
    verify(join(dest, L"ñ.txt"), data);
    CHECK(run({8, KR_FILE_GET, true, source, dest}, KR_FILE_KEEP).error.empty());
    verify(join(dest, L"ñ (2).txt"), data);
    CHECK(run({9, KR_FILE_GET, true, source, join(dest, L"nueva")}).error.empty());
    verify(join(dest, L"nueva\\ñ.txt"), data);
    CHECK(!run({10, KR_FILE_GET, true, join(root, L"no-existe"), dest}).error.empty());
    for (auto name : {L"ñ (1).txt", L"ñ (2).txt", L"ñ.txt", L"nueva\\ñ.txt"})
        CHECK(DeleteFileW(join(dest, name).c_str()));
    CHECK(RemoveDirectoryW(join(dest, L"nueva").c_str()));
    uint32_t ticketId = 11;
    for (uint32_t op : {KR_FILE_GET, KR_FILE_BEGIN}) {
        CHECK(run({ticketId++, op, true, parentOf(source), dest}).error.empty());
        const auto copy = join(dest, L"carpeta");
        verify(join(copy, L"ñ.txt"), data);
        CHECK(run({ticketId++, op, true, parentOf(source), dest}, KR_FILE_SKIP).error.empty());
        CHECK(DeleteFileW(join(copy, L"ñ.txt").c_str()));
        CHECK(DeleteFileW(join(copy, L"cero").c_str()));
        CHECK(RemoveDirectoryW(join(copy, L"vacía").c_str()));
        CHECK(RemoveDirectoryW(copy.c_str()));
    }
    create(join(dest, L"ñ.txt"), "original");
}

void clipTests() {
    using namespace clipfiles;
    EstadoSesion state;
    state.permisos = KR_PERM_VIEW | KR_PERM_FILES;
    state.features = KR_FEATURE_FILES | KR_FEATURE_FILEMANAGER;
    kr_msg_file m{};
    for (auto op : {KR_FILE_CLIPDIR, KR_FILE_CLIPPATH, KR_FILE_CLIPSET, KR_FILE_CLIPOFFER}) {
        m.op = op;
        state.rol = op == KR_FILE_CLIPDIR || op == KR_FILE_CLIPSET ? Rol::Compartiendo : Rol::Viendo;
        CHECK(!file_frame_allowed(state, m));
        state.features |= KR_FEATURE_CLIPFILES;
        CHECK(file_frame_allowed(state, m));
        state.rol = state.rol == Rol::Viendo ? Rol::Compartiendo : Rol::Viendo;
        CHECK(!file_frame_allowed(state, m));
        state.features &= ~KR_FEATURE_CLIPFILES;
    }
    CHECK(intercept(true, 'V', true, true));
    CHECK(!intercept(true, 'V', true, false) && !intercept(true, 'V', false, true));
    CHECK(!intercept(false, 'V', true, true) && !intercept(true, 'C', true, true));
    Paths paths{L"C:\\niños\\📁", L"D:\\x\\" + std::wstring(254, L'z')};
    const auto bytes = dropBytes(paths);
    DROPFILES header{};
    CHECK(bytes.size() >= sizeof header);
    std::memcpy(&header, bytes.data(), sizeof header);
    CHECK(header.pFiles == sizeof header && header.fWide);
    HGLOBAL memory = block(bytes.data(), bytes.size());
    CHECK(memory && readDrop(static_cast<HDROP>(memory)) == paths);
    GlobalFree(memory);
    CHECK(bytes.size() == sizeof header + (paths[0].size() + paths[1].size() + 3) * sizeof(wchar_t));
    CHECK(dropBytes({}).empty() && dropBytes({L"C:\\nul"}).empty());
    CHECK(dropBytes({paths[1] + L"x"}).empty());
    bool cut = false;
    auto packed = pack(paths, false, cut);
    m.data = reinterpret_cast<const uint8_t*>(packed.data());
    m.size = packed.size();
    CHECK(!cut && unpack(m) == paths);
    CHECK(pack(Paths(5, paths.back()), false, cut).size() == 779 && cut);
    CHECK(pack({L"relative"}, true, cut).empty());
    std::wstring dir;
    {
        Temps temps;
        dir = temps.create();
        CHECK(!dir.empty() && temps.create() != dir);
        transfer::Pins pins;
        Paths files;
        CHECK(!temps.roots(dir, {L"no existe"}, files, pins));
        CHECK(!temps.roots(dir, {L".."}, files, pins));
        create(transfer::join(dir, L"ñ.txt"), "prueba");
        CHECK(!temps.roots(transfer::parentOf(dir), {L"ñ.txt"}, files, pins));
        CHECK(temps.roots(dir, {L"ñ.txt"}, files, pins) && files.size() == 1);
    }
    CHECK(GetFileAttributesW(dir.c_str()) == INVALID_FILE_ATTRIBUTES);
}

void limits(const std::wstring& dest) {
    Wire replies;
    transfer::Endpoint b(false, dest, writeTo(replies), [](bool, const transfer::Progress&) {}, [] { return false; });
    kr_msg_file m{};
    m.op = KR_FILE_BEGIN;
    m.id = 1;
    m.data = reinterpret_cast<const uint8_t*>("a");
    m.size = 1;
    auto reply = [&](uint32_t op) {
        kr_msg_file result{};
        CHECK(replies.size() == 1);
        CHECK(kr_msg_decode_file(replies.front().data(), replies.front().size(), &result) == KR_OK);
        CHECK(result.op == op && result.id == m.id);
        replies.clear();
    };
    m.parent = 41;  // nunca se creó
    b.handle(m);
    reply(KR_FILE_CANCEL);
    m.parent = 0;
    m.offset = KR_FILE_LIMIT;
    for (uint32_t i : {3u, 5u}) {
        m.id = i;
        b.handle(m);
        reply(KR_FILE_ACK);
        b.cancel(false, m.id);
        reply(KR_FILE_CANCEL);
    }
    m.id = 7;
    m.offset = 1;
    b.handle(m);
    reply(KR_FILE_CANCEL);
}
}  // namespace

int main() {
    names();
    clipTests();
    wchar_t tmp[MAX_PATH]{}, path[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH, tmp) && GetTempFileNameW(tmp, L"k51", 0, path));
    CHECK(DeleteFileW(path) && CreateDirectoryW(path, nullptr));
    const std::wstring root(path), folder = root + L"\\carpeta", dest = root + L"\\destino";
    const std::wstring file = folder + L"\\ñ.txt", copy = dest + L"\\ñ (2).txt";
    CHECK(CreateDirectoryW(folder.c_str(), nullptr));
    CHECK(CreateDirectoryW((folder + L"\\vacía").c_str(), nullptr));
    const std::string data(KR_FILE_BLOCK * 2 + 123, 'x');
    create(file, data);
    create(folder + L"\\cero", "");
    limits(dest);
    CHECK(RemoveDirectoryW(dest.c_str()));
    for (uint32_t damage : {KR_FILE_DATA, KR_FILE_END, KR_FILE_CANCEL}) {
        exchange(file, dest, damage);
        CHECK(RemoveDirectoryW(dest.c_str()));  // tampoco dejó un .part
    }
    CHECK(CreateDirectoryW(dest.c_str(), nullptr));
    create(dest + L"\\ñ.txt", "original");
    junctionTest(root, dest);
    managerTests(root, file, dest, data);
    exchange(file, dest, 0);
    verify(copy, data);
    verify(dest + L"\\ñ.txt", "original");
    exchange(folder, dest, 0);
    verify(dest + L"\\carpeta\\ñ.txt", data);
    verify(dest + L"\\carpeta\\cero", "");
    CHECK(DeleteFileW(copy.c_str()) && DeleteFileW((dest + L"\\ñ.txt").c_str()));
    for (const auto& dir : {folder, dest + L"\\carpeta"}) {
        CHECK(DeleteFileW((dir + L"\\ñ.txt").c_str()) && DeleteFileW((dir + L"\\cero").c_str()));
        CHECK(RemoveDirectoryW((dir + L"\\vacía").c_str()) && RemoveDirectoryW(dir.c_str()));
    }
    CHECK(RemoveDirectoryW(dest.c_str()) && RemoveDirectoryW(path));
    std::printf("OK: permisos, nombres, bloques, SHA-256, cancelación, duplicados y carpetas\n");
}
