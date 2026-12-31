// Incluido en sesion.cpp. Nunca se retiene g->cs al recorrer carpetas o leer y escribir archivos.
void progress_changed(Session* ctx) {
    if (!ctx->progressPending) ctx->progressPending = PostMessageW(g->ventana, g->mensaje, 5, ctx->vista.generation) != 0;
}

unsigned __stdcall file_worker(void* data) {
    auto* ctx = static_cast<Session*>(data);
    HANDLE events[] = {g->parar, ctx->fileEvent};
    std::unique_ptr<transfer::Endpoint> endpoint;
    uint32_t current = 0;
    while (WaitForMultipleObjects(2, events, FALSE, endpoint ? 500 : INFINITE) != WAIT_OBJECT_0) {
        std::vector<std::wstring> paths;
        std::vector<uint8_t> bytes;
        uint32_t generation, cancel[2]{};
        bool allowed, technician;
        {
            Bloqueo lock(&g->cs);
            if (ctx->vista.rol == Rol::Ninguno) break;
            generation = ctx->vista.generation;
            allowed = files_allowed(ctx->vista);
            technician = ctx->vista.rol == Rol::Viendo;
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
        auto update = [ctx, generation](bool sending, const transfer::Progress& progress) {
            Bloqueo lock(&g->cs);
            if (generation != ctx->vista.generation || !files_allowed(ctx->vista)) return;
            const bool changed = ctx->progress[sending].id != progress.id;
            ctx->progress[sending] = progress;
            if (changed || !progress.id || GetTickCount() - ctx->lastProgress[sending] >= 100) {
                ctx->lastProgress[sending] = GetTickCount();
                progress_changed(ctx);
            }
        };
        auto interrupted = [ctx, generation]() {
            Bloqueo lock(&g->cs);
            return generation != ctx->vista.generation || !files_allowed(ctx->vista) || ctx->cancel[1] != 0;
        };
        if (!endpoint) endpoint = std::make_unique<transfer::Endpoint>(technician, L"", output, update, interrupted);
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
        if (!bytes.empty() && kr_msg_decode_file(bytes.data(), bytes.size(), &m) == KR_OK) endpoint->handle(m);
        if (!paths.empty()) endpoint->submit(paths);
        endpoint->checkTimeout();
    }
    return 0;
}
