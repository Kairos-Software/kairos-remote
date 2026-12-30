// Dos extremos conectados por mensajes nanopb reales, solo dentro de una carpeta temporal propia.
#include "sesion.h"
#include "transfer.h"
#include <cstdio>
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
