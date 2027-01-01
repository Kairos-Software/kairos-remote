// Incluido en sesion.cpp. Nunca se retiene g->cs al recorrer carpetas o leer y escribir archivos.
void progress_changed(Session* ctx) {
    if (!ctx->progressPending) ctx->progressPending = PostMessageW(g->ventana, g->mensaje, 5, ctx->vista.generation) != 0;
}

#include "clip_worker.inc"

unsigned __stdcall file_worker(void* data) {
    auto* ctx = static_cast<Session*>(data);
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    HANDLE events[] = {g->parar, ctx->fileEvent};
    std::unique_ptr<transfer::Endpoint> endpoint;
    ClipWorker clip(ctx);
    uint32_t current = 0;
    while (WaitForMultipleObjects(2, events, FALSE, endpoint ? 200 : INFINITE) != WAIT_OBJECT_0) {
        std::vector<std::wstring> paths;
        std::vector<uint8_t> bytes;
        uint32_t generation, cancel[2]{};
        bool allowed, technician, manager, clips;
        transfer::Request command;
        {
            Bloqueo lock(&g->cs);
            if (ctx->vista.rol == Rol::Ninguno) break;
            generation = ctx->vista.generation;
            allowed = files_allowed(ctx->vista);
            technician = ctx->vista.rol == Rol::Viendo;
            manager = manager_allowed(ctx->vista);
            clips = clipfiles_allowed(ctx->vista);
            if (manager && !clip.ownsEngine() && !ctx->commands.empty()) {
                command = std::move(ctx->commands.front());
                ctx->commands.pop_front();
                if (!ctx->commands.empty()) SetEvent(ctx->fileEvent);
            }
            if (allowed) {
                paths.swap(ctx->paths);
                for (int i = 0; i < 2; ++i) std::swap(cancel[i], ctx->cancel[i]);
                if (!ctx->incoming.empty()) {
                    bytes.swap(ctx->incoming.front());
                    ctx->incoming.pop_front();
                    if (!ctx->incoming.empty()) SetEvent(ctx->fileEvent);
                }
            }
        }
        if (!allowed || current != generation) endpoint.reset();
        if (!allowed) continue;
        current = generation;
        auto output = [ctx, generation](kr_msg_file m) {
            Bloqueo lock(&g->cs);
            if (generation != ctx->vista.generation || !files_allowed(ctx->vista)) return;
            if (g->cola.size() >= 512) { terminar_sesion(generation); return; }
            std::memcpy(m.session_id, ctx->sesion, sizeof m.session_id);
            uint8_t buf[KR_MAX_FILE_PAYLOAD];
            size_t n = 0;
            if (kr_msg_encode_file(&m, buf, sizeof buf, &n) == KR_OK)
                encolar(ctx, armar_trama(KR_FRAME_FILE, buf, n));
        };
        clip.output = output;
        auto update = [ctx, generation, &endpoint, &clip](bool sending, const transfer::Progress& progress) {
            Bloqueo lock(&g->cs);
            if (generation != ctx->vista.generation || !files_allowed(ctx->vista)) return;
            const bool managed = endpoint && endpoint->managedCopy();
            // El gestor se actualiza por su temporizador. Nunca disparar el diálogo de 051.
            if (managed) {
                if (clip.copying()) clip.progress(progress);
                else if (ctx->vista.rol == Rol::Viendo) ctx->managerProgress = progress;
                return;
            }
            const bool changed = ctx->progress[sending].id != progress.id;
            ctx->progress[sending] = progress;
            if (changed || !progress.id || GetTickCount() - ctx->lastProgress[sending] >= 100) {
                ctx->lastProgress[sending] = GetTickCount();
                progress_changed(ctx);
            }
        };
        auto interrupted = [ctx, generation, &clip]() {
            Bloqueo lock(&g->cs);
            return generation != ctx->vista.generation || !files_allowed(ctx->vista) || ctx->cancel[1] != 0 ||
                   (clip.copying() ? ctx->cancelPaste :
                   (!ctx->commands.empty() && ctx->commands.front().op == KR_FILE_RELEASE));
        };
        if (!endpoint) {
            endpoint = std::make_unique<transfer::Endpoint>(technician, L"", output, update, interrupted);
            if (manager) endpoint->enableManager([ctx, generation, &clip](transfer::Reply reply) {
                if (clip.reply(reply)) return;
                Bloqueo lock(&g->cs);
                if (ctx->vista.generation != generation || ctx->vista.rol != Rol::Viendo ||
                    !manager_allowed(ctx->vista) || ctx->replies.size() >= 32) return;
                ctx->replies.push_back(std::move(reply));
            });
        }
        if (command.id) endpoint->request(command);
        if (cancel[0]) endpoint->cancel(false, cancel[0]);
        if (cancel[1]) {
            if (cancel[1] == UINT32_MAX) {
                if (paths.empty()) endpoint->cancel(true, cancel[1]);
                else {
                    paths.clear();
                    update(true, {L"", L"Envío cancelado"});
                }
            } else endpoint->cancel(true, cancel[1]);
        }
        kr_msg_file m{};
        if (!bytes.empty() && kr_msg_decode_file(bytes.data(), bytes.size(), &m) == KR_OK &&
            !(clips && clip.handle(m))) endpoint->handle(m);
        if (!paths.empty()) {
            if (endpoint->managedCopy()) {
                Bloqueo lock(&g->cs);
                ctx->progress[1] = {L"", L"Hay una transferencia en curso"};
                if (files_allowed(ctx->vista)) progress_changed(ctx);
            } else endpoint->submit(paths);
        }
        endpoint->checkTimeout();
        if (clips) {
            if (technician) clip.tick(*endpoint);
            else clip.watch();
        }
    }
    endpoint.reset();
    if (SUCCEEDED(com)) CoUninitialize();
    return 0;
}
