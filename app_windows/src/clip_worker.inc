// 057. Una instancia por hilo de archivos. Solo el hilo accede al lote y a sus temporales.
class ClipWorker {
    using Paths = clipfiles::Paths;
    enum Phase { Idle, Waiting, Directory, Copy, Setting } phase = Idle;
    Session* ctx;
    clipfiles::Temps temps;
    std::wstring folder, issued;
    Paths paths, offered;
    bool upload = false, truncated = false, offerShort = false;
    kr_msg_input click{};
    uint32_t serial = 0x80000000u, ticket = 0;
    size_t index = 0;
    ULONGLONG since = 0;
    transfer::Reply answer;

    void send(uint32_t id, uint32_t op, const std::wstring& path = {}, const std::string& data = {},
              uint32_t offset = 0) {
        const auto bytes = transfer::utf8(path);
        kr_msg_file m{};
        m.id = id;
        m.op = op;
        m.path = reinterpret_cast<const uint8_t*>(bytes.data());
        m.path_size = bytes.size();
        m.data = reinterpret_cast<const uint8_t*>(data.data());
        m.size = data.size();
        m.offset = offset;
        output(m);
    }

    bool put(const std::wstring& dir, const Paths& names) {
        Paths files;
        transfer::Pins pins;
        if (!temps.roots(dir, names, files, pins)) return false;
        for (int i = 0; i < 20; ++i) {
            {
                Bloqueo lock(&g->cs);
                if (!clipfiles_allowed(ctx->vista) || ctx->cancelPaste) return false;
            }
#ifdef KAIROS_TEST_CAPTURE
            return test_put_files(files);
#else
            if (clipfiles::put(g->ventana, files)) return true;
            Sleep(25);
#endif
        }
        return false;
    }

    bool paste() {
        // Encolar el gesto completo bajo el mismo bloqueo, solo después de RESULT satisfactorio.
        Bloqueo lock(&g->cs);
        if (ctx->cancelPaste || !clipfiles_allowed(ctx->vista)) return false;
        const auto generation = ctx->vista.generation;
        if (click.button) {
            click.kind = KR_INPUT_MOUSE_DOWN;
            if (!send_input(click, generation)) return false;
            click.kind = KR_INPUT_MOUSE_UP;
            if (!send_input(click, generation)) return false;
        }
        kr_msg_input key{};
        for (auto value : {VK_CONTROL, int('V'), -int('V'), -VK_CONTROL}) {
            key.kind = value > 0 ? KR_INPUT_KEY_DOWN : KR_INPUT_KEY_UP;
            key.key = static_cast<uint32_t>(value > 0 ? value : -value);
            if (!send_input(key, generation)) return false;
        }
        return true;
    }

    void finish(std::wstring text) {
        phase = Idle;
        ticket = 0;
        answer = {};
        paths.clear();
        folder.clear();
        Bloqueo lock(&g->cs);
        ctx->cancelPaste = false;
        ctx->vista.clipFiles = {text, false, false, 0, GetTickCount64() + 6500};
        SetEvent(ctx->fileEvent);
    }

    void startRoot(transfer::Endpoint& endpoint) {
        phase = Copy;
        ticket = ++serial;
        answer = {};
        progress({});
        endpoint.request({ticket, static_cast<uint32_t>(upload ? KR_FILE_BEGIN : KR_FILE_GET), upload, paths[index], folder});
    }

    void next(transfer::Endpoint& endpoint) {
        if (index < paths.size()) { startRoot(endpoint); return; }
        if (upload) {
            phase = Setting;
            ticket = ++serial;
            since = GetTickCount64();
            send(ticket, KR_FILE_CLIPSET, folder, clipfiles::pack(paths, true, truncated));
        } else {
            Paths names;
            for (const auto& path : paths) names.push_back(clipfiles::leaf(path));
            if (!put(folder, names)) finish(L"No se pudo preparar el portapapeles");
            else finish(truncated ? L"Listo para pegar · selección parcial" : L"Listo para pegar");
        }
    }

public:
    std::function<void(kr_msg_file)> output;
    explicit ClipWorker(Session* session) : ctx(session) {}
    bool ownsEngine() const { return phase != Idle && phase != Waiting; }
    bool copying() const { return phase == Copy; }

    void progress(const transfer::Progress& p) {
        const auto part = p.total ? p.bytes * 100ull / p.total : 0;
        // El protocolo 055 no adelanta el tamaño de una carpeta. Identificar el archivo
        // activo para que el porcentaje de un hijo no se confunda con el del árbol entero.
        const bool child = !p.name.empty() && p.name != clipfiles::leaf(paths[index]);
        Bloqueo lock(&g->cs);
        auto& status = ctx->vista.clipFiles;
        status.percent = static_cast<unsigned>(child ? part : (index * 100 + part) / paths.size());
        status.text = L"Copiando " + std::to_wstring(paths.size()) +
            (paths.size() == 1 ? L" elemento" : L" elementos") +
            (upload ? L" al equipo remoto" : L" a este equipo") + (truncated ? L" · parcial" : L"");
        if (child) status.text += L" · " + p.name;
    }

    bool reply(const transfer::Reply& r) {
        if (!copying() || (r.id != ticket && r.op != KR_FILE_CONFLICT)) return false;
        answer = r;
        SetEvent(ctx->fileEvent);
        return true;
    }

    void watch() {
        Paths files;
#ifdef KAIROS_TEST_CAPTURE
        files = test_read_files();
#else
        // No reenviar escrituras de esta aplicación, ni siquiera desde otra sesión simultánea.
        const DWORD sequence = GetClipboardSequenceNumber();
        if (sequence == ctx->fileSequence || !OpenClipboard(g->ventana)) return;
        if (GetClipboardOwner() != g->ventana && IsClipboardFormatAvailable(CF_HDROP))
            files = clipfiles::readDrop(static_cast<HDROP>(GetClipboardData(CF_HDROP)));
        ctx->fileSequence = GetClipboardSequenceNumber();
        CloseClipboard();
#endif
        if (files.empty()) return;
        bool shortened = false;
        const auto data = clipfiles::pack(files, false, shortened);
        if (!data.empty()) send(++serial, KR_FILE_CLIPOFFER, {}, data, shortened ? 1u : 0u);
    }

    bool handle(const kr_msg_file& m) {
        if (m.op == KR_FILE_CLIPDIR) {
            issued = temps.create();
            if (issued.empty()) send(m.id, KR_FILE_RESULT, {}, "No se pudo crear la carpeta temporal");
            else send(m.id, KR_FILE_CLIPPATH, issued);
        } else if (m.op == KR_FILE_CLIPSET) {
            const auto dir = transfer::wide(m.path, m.path_size);
            const bool ok = dir == issued && put(dir, clipfiles::unpack(m));
            if (ok) issued.clear();
            send(m.id, KR_FILE_RESULT, {}, ok ? "" : "Carpeta o portapapeles no disponible");
        } else if (m.op == KR_FILE_CLIPOFFER) {
            offered = clipfiles::unpack(m);
            offerShort = m.offset != 0;
        } else if (m.op == KR_FILE_CLIPPATH) {
            if (phase == Directory && m.id == ticket) folder = transfer::wide(m.path, m.path_size);
        } else if (m.op == KR_FILE_RESULT && m.id == ticket && (phase == Directory || phase == Setting)) {
            if (m.size || phase == Directory) finish(L"No se pudo preparar el pegado remoto");
            else finish(paste() ? L"Pegado solicitado" : L"Pegado cancelado");
        } else return false;
        return true;
    }

    void tick(transfer::Endpoint& endpoint) {
        bool cancel;
        {
            Bloqueo lock(&g->cs);
            if (!clipfiles_allowed(ctx->vista)) return;
            auto& status = ctx->vista.clipFiles;
            if (phase == Idle && (!ctx->paste.empty() || !offered.empty())) {
                upload = !ctx->paste.empty();
                paths.swap(upload ? ctx->paste : offered);
                truncated = !upload && offerShort;
                click = ctx->pasteClick;
                index = 0;
                phase = Waiting;
                status = {L"Esperando al gestor de archivos", true};
            }
            if (phase == Idle) return;
            status.managerWaiting = ownsEngine() && !ctx->commands.empty();
            cancel = ctx->cancelPaste;
        }
        if (cancel || answer.op == KR_FILE_CONFLICT) {
            const bool conflict = answer.op == KR_FILE_CONFLICT;
            if (copying()) endpoint.request({ticket, KR_FILE_RELEASE, false, {}, {}});
            finish(conflict ? L"Hay nombres repetidos en la selección" : L"Copia cancelada");
            return;
        }
        if (phase == Waiting) {
            if (endpoint.busy()) return;
            if (upload) {
                if (clipfiles::pack(paths, true, truncated).empty() || truncated) {
                    finish(L"Selección inválida o demasiado larga");
                    return;
                }
                phase = Directory;
                ticket = ++serial;
                since = GetTickCount64();
                progress({});
                send(ticket, KR_FILE_CLIPDIR);
            } else {
                folder = temps.create();
                if (folder.empty()) finish(L"No se pudo crear la carpeta temporal");
                else next(endpoint);
            }
        } else if (phase == Directory && !folder.empty()) next(endpoint);
        else if ((phase == Directory || phase == Setting) && GetTickCount64() - since > 30000)
            finish(L"Sin respuesta del equipo remoto");
        else if (phase == Copy && answer.id) {
            if (!answer.error.empty()) { finish(answer.error); return; }
            answer = {};
            ++index;
            next(endpoint);
        }
    }
};
