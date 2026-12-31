// Parte de Endpoint. Una orden de copia por vez y un listado remoto independiente.
    ULONGLONG jobActivity = 0, listActivity = 0;
    uint32_t actionId = 0;

    void result(uint32_t id, const std::wstring& error) {
        const auto data = utf8(error);
        send(id, KR_FILE_RESULT, 0, reinterpret_cast<const uint8_t*>(data.data()), data.size());
    }

    void finishJob(const std::wstring& error) {
        if (!job.id) return;
        if (technicianSide) {
            send(job.id, KR_FILE_RELEASE);
            publish({job.id, job.op, error, {}});
        } else if (job.op == KR_FILE_GET || !error.empty()) result(job.id, error);
        job = {};
        root = legacyRoot;
        jobActivity = 0;
        folders.clear();
        destinationPins.clear();
        gotRoot = false;
    }

    void nextPage() {
        const auto first = static_cast<uint32_t>(listIndex);
        const auto bytes = page(listing, listIndex);
        send(listId, KR_FILE_PAGE, first, bytes.data(), bytes.size());
        if (bytes.front()) { listId = 0; listing = {}; }
        listActivity = GetTickCount64();
    }

    void decide(uint32_t id, uint32_t choice) {
        if (rx && rx->waiting && rx->progress.id == id && !startIncoming(choice))
            stop(false, L"No se pudo guardar en el destino");
    }

    void control(const kr_msg_file& m) {
        const auto path = wide(m.path, m.path_size);
        const auto text = m.op == KR_FILE_PAGE ? std::wstring{} : wide(m.data, m.size);
        if (technicianSide) {
            if (m.op == KR_FILE_PAGE && m.id == listId) {
                listActivity = GetTickCount64();
                if (!appendPage(listing, m, listingRoot)) {
                    publish({listId, KR_FILE_LIST, L"Listado fuera de orden", {}});
                } else if (!listing.finished) {
                    send(listId, KR_FILE_NEXT, static_cast<uint32_t>(listing.rows.size()));
                    return;
                } else publish({listId, KR_FILE_LIST, {}, std::move(listing)});
                listId = 0;
                listing = {};
            } else if (m.op == KR_FILE_RESULT) {
                if (m.id == job.id) {
                    if (tx || rx) {
                        if (!text.empty()) stop(!!tx, text.c_str(), false, false);
                    } else finishJob(text.empty() && !gotRoot ? L"Descarga incompleta" : text);
                } else if (m.id == listId) {
                    listId = 0;
                    listing = {};
                    publish({m.id, KR_FILE_LIST, text.empty() ? L"Listado incompleto" : text, {}});
                } else if (m.id == actionId) {
                    actionId = 0;
                    publish({m.id, KR_FILE_RESULT, text, {}});
                }
            } else if (m.op == KR_FILE_CONFLICT && job.id && tx && !tx->waiting && tx->progress.id == m.id &&
                       !tx->progress.bytes && tx->progress.name == text) {
                tx->waiting = true;
                publish({m.id, KR_FILE_CONFLICT, text, {}});
            }
            return;
        }
        switch (m.op) {
        case KR_FILE_LIST: {
            listId = m.id;
            listIndex = 0;
            const auto error = browse(path, listing);
            if (error.empty()) nextPage();
            else { result(m.id, error); listId = 0; listing = {}; }
            break;
        }
        case KR_FILE_NEXT:
            if (m.id == listId && listIndex == m.offset) nextPage();
            else result(m.id, L"Listado vencido o fuera de orden");
            break;
        case KR_FILE_MKDIR: case KR_FILE_RENAME: case KR_FILE_TRASH:
            result(m.id, change(m.op, path, text));
            break;
        case KR_FILE_GET:
            if (job.id || tx || rx) { result(m.id, L"Hay una transferencia activa"); break; }
            job = {m.id, m.op, true, path, {}};
            submit({path});
            break;
        case KR_FILE_CHOICE:
            decide(m.id, m.offset);
            break;
        case KR_FILE_RELEASE:
            if (m.id == job.id) {
                if (rx || tx) stop(!!tx, L"Transferencia cancelada", false, false);
                else finishJob({});
            }
            break;
        }
    }

    bool listingRoot = false;
public:
    void enableManager(std::function<void(Reply)> notify) {
        publish = std::move(notify);
        manager = true;
    }

    void request(const Request& r) {
        if (!manager || !technicianSide || !r.id) return;
        if (r.op == KR_FILE_CHOICE) {
            if (r.choice < KR_FILE_REPLACE || r.choice > KR_FILE_KEEP) return;
            if (tx && tx->waiting && tx->progress.id == r.id) {
                tx->waiting = false;
                tx->last = GetTickCount64();
                send(r.id, r.op, r.choice);
            } else decide(r.id, r.choice);
            return;
        }
        if (r.op == KR_FILE_RELEASE) {
            if (r.id == job.id) {
                if (tx || rx) stop(!!tx, L"Transferencia cancelada");
                else finishJob(L"Transferencia cancelada");
            }
            return;
        }
        const bool copy = r.op == KR_FILE_GET || r.op == KR_FILE_BEGIN;
        if ((r.op != KR_FILE_LIST || !r.path.empty()) && (!absolute(r.path) || utf8(r.path).empty())) {
            publish({r.id, r.op, L"Ruta no válida", {}});
            return;
        }
        if (copy) {
            if (!absolute(r.name) || utf8(r.name).empty() || r.path.size() == 3 || tx || rx || job.id) {
                publish({r.id, r.op, L"Destino no válido o transferencia en curso", {}});
                return;
            }
            folders.clear();
            job = r;
            jobActivity = GetTickCount64();
            if (r.op == KR_FILE_BEGIN) submit({r.path});
            else send(r.id, r.op, 0, nullptr, 0, 0, r.path);
            return;
        }
        if (r.op == KR_FILE_LIST) {
            if (r.remote) {
                listingRoot = r.path.empty();
                listing = {};
                listId = r.id;
                listActivity = GetTickCount64();
                send(r.id, r.op, 0, nullptr, 0, 0, r.path);
            } else {
                Reply reply{r.id, r.op, {}, {}};
                reply.error = browse(r.path, reply.listing);
                publish(std::move(reply));
            }
            return;
        }
        if (r.op != KR_FILE_MKDIR && r.op != KR_FILE_RENAME && r.op != KR_FILE_TRASH) return;
        if ((r.op != KR_FILE_MKDIR && r.path.size() <= 3) ||
            (r.op != KR_FILE_TRASH && (!validName(r.name) || utf8(r.name).empty()))) {
            publish({r.id, r.op, L"Nombre no válido", {}});
        } else if (!r.remote) publish({r.id, r.op, change(r.op, r.path, r.name), {}});
        else {
            actionId = r.id;
            const auto name = utf8(r.name);
            send(r.id, r.op, 0, reinterpret_cast<const uint8_t*>(name.data()), name.size(), 0, r.path);
        }
    }
