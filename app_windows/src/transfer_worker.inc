// Incluido en sesion.cpp. Nunca se retiene g->cs al recorrer carpetas o leer y escribir archivos.
void progress_changed() {
    if (!g->progressPending) g->progressPending = PostMessageW(g->ventana, g->mensaje, 5, 0) != 0;
}

unsigned __stdcall file_worker(void*) {
    HANDLE events[] = {g->parar, g->fileEvent};
    std::unique_ptr<transfer::Endpoint> endpoint;
    uint32_t current = 0;
    while (WaitForMultipleObjects(2, events, FALSE, endpoint ? 500 : INFINITE) != WAIT_OBJECT_0) {
        std::vector<std::wstring> paths;
        std::vector<uint8_t> bytes;
        uint32_t generation, cancel[2]{};
        bool allowed, technician;
        {
            Bloqueo lock(&g->cs);
            generation = g->vista.generation;
            allowed = files_allowed(g->vista);
            technician = g->vista.rol == Rol::Viendo;
            if (allowed) {
                paths.swap(g->paths);
                for (int i = 0; i < 2; ++i) std::swap(cancel[i], g->cancel[i]);
                if (!g->incoming.empty()) {
                    bytes.swap(g->incoming.front());
                    g->incoming.pop_front();
                    if (!g->incoming.empty()) SetEvent(g->fileEvent);
                }
            }
        }
        if (!allowed || current != generation) endpoint.reset();
        if (!allowed) continue;
        current = generation;
        auto output = [generation](kr_msg_file m) {
            Bloqueo lock(&g->cs);
            if (generation != g->vista.generation || !files_allowed(g->vista)) return;
            if (g->cola.size() >= 512) { terminar_sesion(); return; }
            std::memcpy(m.session_id, g->sesion, sizeof m.session_id);
            uint8_t buf[KR_MAX_FILE_PAYLOAD];
            size_t n = 0;
            if (kr_msg_encode_file(&m, buf, sizeof buf, &n) == KR_OK)
                encolar(armar_trama(KR_FRAME_FILE, buf, n));
        };
        auto update = [generation](bool sending, const transfer::Progress& progress) {
            Bloqueo lock(&g->cs);
            if (generation != g->vista.generation || !files_allowed(g->vista)) return;
            const bool changed = g->progress[sending].id != progress.id;
            g->progress[sending] = progress;
            if (changed || !progress.id || GetTickCount() - g->lastProgress[sending] >= 100) {
                g->lastProgress[sending] = GetTickCount();
                progress_changed();
            }
        };
        auto interrupted = [generation]() {
            Bloqueo lock(&g->cs);
            return generation != g->vista.generation || !files_allowed(g->vista) || g->cancel[1] != 0;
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
