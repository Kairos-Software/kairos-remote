// Ventana del técnico. Una instancia por generación, incluso si cambia la pestaña activa.
struct FileWindow : std::enable_shared_from_this<FileWindow> {
    using Row = transfer::Row;
    using Request = transfer::Request;
    struct Panel {
        std::wstring path, pending, error, device, code;
        std::vector<Row> rows;
        std::vector<std::wstring> back, history, roots;
        std::vector<bool> selected;
        uint32_t loading = 0;
        int first = 0, focus = -1, anchor = -1, column = 0, visible = 0;
        bool descending = false, clipped = false, returning = false;
        RectF card, address, header, list, track, thumb;
        REAL columns[5]{};
        int count() const { return static_cast<int>(rows.size()); }
        int limit() const { return std::max(0, count() - visible); }
        int marked() const { return static_cast<int>(std::count(selected.begin(), selected.end(), true)); }
        void reset() {
            selected.assign(rows.size(), false);
            first = 0;
            anchor = focus = -1;
        }
        void sortRows() {
            std::sort(rows.begin(), rows.end(), [&](const Row& a, const Row& b) {
                if (!column && (a.kind == transfer::File) != (b.kind == transfer::File))
                    return b.kind == transfer::File;
                const auto x = column == 1 ? uint64_t(a.kind) : column == 2 ? a.size : a.modified;
                const auto y = column == 1 ? uint64_t(b.kind) : column == 2 ? b.size : b.modified;
                const int order = column && x != y ? (x < y ? -1 : 1) : _wcsicmp(a.name.c_str(), b.name.c_str());
                return descending ? order > 0 : order < 0;
            });
            reset();
        }
        void select(int index, bool ctrl, bool shift) {
            if (index < 0 || index >= count()) return;
            if (!ctrl) selected.assign(rows.size(), false);
            if (!shift || anchor < 0) anchor = index;
            focus = index;
            if (shift) {
                for (int i = std::min(index, anchor); i <= std::max(index, anchor); ++i) selected[i] = true;
            } else selected[index] = !selected[index];
            first = std::max(0, std::min(first, index));
            if (index >= first + visible) first = std::min(limit(), index - visible + 1);
        }
        std::wstring full(int index) const {
            const auto& row = rows[index];
            return path.empty() ? row.path : transfer::join(path, row.name);
        }
    } panes[2];
    enum Action { Back = 1, Up, Home, Refresh, Address, Menu, Upload, Download, NewFolder,
                  Rename, Trash, Cancel, Close, Replace, Skip, Keep, All, Confirm, Dismiss };
    struct Hit { RectF box; int action, side; };
    std::vector<Hit> hits;
    HWND hwnd = nullptr, editor = nullptr;
    HFONT font = nullptr;
    HBRUSH field = nullptr;
    WNDPROC oldEdit = nullptr;
    uint32_t generation = 0, serial = 0, conflict = 0, policy = 0;
    std::deque<Request> queue;
    std::vector<std::wstring> dropped;
    transfer::Progress progress;
    std::wstring status, question;
    int active = 0, editing = 0, dragging = -1, scrolling = -1, prompt = 0;
    bool all = false, running = false, moved = false, canceling = false;
    REAL scale = 1, width = 0, height = 0, rowHeight = 32, grab = 0;
    PointF down, mouse{-1, -1};
    RectF editBox;
    ULONGLONG dispatched = 0;

    uint32_t ticket() { return ++serial; }
    void redraw() { if (hwnd) InvalidateRect(hwnd, nullptr, FALSE); }
    void visit(int side, std::wstring path, bool returning = false) {
        auto& p = panes[side];
        if (p.loading) return;
        if (path.size() > 3 && path.back() == L'\\') path.pop_back();
        if (!path.empty() && !transfer::absolute(path)) { status = L"Escribí una ruta como C:\\Datos"; redraw(); return; }
        const uint32_t id = ticket();
        if (!manager_request(generation, {id, KR_FILE_LIST, side != 0, path, {}})) {
            status = L"No se pudo pedir el listado";
            redraw();
            return;
        }
        p.pending = path;
        p.returning = returning;
        p.loading = id;
        p.error.clear();
        p.clipped = false;
        redraw();
    }
    void listed(Panel& p, transfer::Reply& reply) {
        p.loading = 0;
        p.error = reply.error;
        if (!p.error.empty()) { p.rows.clear(); p.reset(); p.path = p.pending; return; }
        if (p.path != p.pending) {
            if (p.returning && !p.back.empty()) p.back.pop_back();
            else {
                if (p.back.size() >= 64) p.back.erase(p.back.begin());
                p.back.push_back(p.path);
            }
            p.path = p.pending;
        }
        if (!p.path.empty()) {
            auto& recent = p.history;
            recent.erase(std::remove(recent.begin(), recent.end(), p.path), recent.end());
            recent.insert(recent.begin(), p.path);
            if (recent.size() > 12) recent.pop_back();
        }
        p.rows = std::move(reply.listing.rows);
        p.clipped = reply.listing.clipped;
        if (p.path.empty()) {
            p.roots.clear();
            for (const auto& row : p.rows) p.roots.push_back(row.path);
        }
        p.sortRows();
    }

    bool enqueue(uint32_t op, bool remote, const std::vector<std::wstring>& paths, const std::wstring& name) {
        if (paths.empty() || paths.size() + queue.size() > transfer::maxEntries) {
            status = L"Seleccioná entre 1 y 4096 elementos";
            return false;
        }
        if (queue.empty()) { policy = 0; all = false; status.clear(); }
        const auto batch = serial + 1;
        for (const auto& path : paths) queue.push_back({ticket(), op, remote, path, name, 0, batch});
        return true;
    }
    void copy(int source) {
        auto& src = panes[source];
        auto& dst = panes[1 - source];
        if (dst.path.empty() || dst.loading || !dst.error.empty()) {
            status = L"Abrí una carpeta de destino";
        } else if (!source && !dropped.empty()) {
            if (enqueue(KR_FILE_BEGIN, true, dropped, dst.path)) dropped.clear();
        } else if (src.path.empty() || src.loading) status = L"Elegí archivos o carpetas dentro de una unidad";
        else {
            std::vector<std::wstring> paths;
            for (int i = 0; i < src.count(); ++i) if (src.selected[i]) paths.push_back(src.full(i));
            enqueue(source ? KR_FILE_GET : KR_FILE_BEGIN, !source, paths, dst.path);
        }
        redraw();
    }
    void acceptDrop(std::vector<std::wstring> paths, bool onViewer = false) {
        if (paths.empty()) { status = L"Selección no válida"; return; }
        dropped = std::move(paths);
        if (!onViewer && !panes[1].path.empty() && !panes[1].loading && panes[1].error.empty()) copy(0);
        else status = std::to_wstring(dropped.size()) + L" en espera. Elegí el destino remoto y pulsá Cargar.";
        redraw();
    }
    void answer(uint32_t choice) {
        if (all) policy = choice;
        manager_request(generation, {conflict, KR_FILE_CHOICE, false, {}, {}, choice});
        conflict = 0;
        prompt = 0;
        redraw();
    }
    void cancel() {
        dropped.clear();
        policy = 0;
        if (running) {
            const auto& r = queue.front();
            if (r.op == KR_FILE_GET || r.op == KR_FILE_BEGIN)
                manager_request(generation, {r.id, KR_FILE_RELEASE, false, {}, {}});
            queue.resize(1);
            canceling = true;
        } else queue.clear();
        if (conflict) prompt = 0;
        conflict = 0;
        status = L"Cola cancelada";
        redraw();
    }
    void tick() {
        transfer::Reply reply;
        bool dirty = false;
        while (manager_reply(generation, reply)) {
            dirty = true;
            if (reply.op == KR_FILE_LIST) {
                for (auto& p : panes) if (p.loading == reply.id) listed(p, reply);
            } else if (reply.op == KR_FILE_CONFLICT) {
                if (!running || canceling) continue;
                conflict = reply.id;
                question = reply.error;
                if (policy) answer(policy);
                else { endEdit(false); prompt = Replace; all = false; }
            } else if (running && reply.id == queue.front().id) {
                const auto done = queue.front();
                queue.pop_front();
                if (queue.empty() || queue.front().batch != done.batch) { policy = 0; all = false; }
                running = false;
                conflict = 0;
                if (prompt == Replace) prompt = 0;
                progress = {};
                if (!reply.error.empty()) {
                    status = reply.error;
                    queue.clear();
                } else if (!canceling) status = queue.empty() ? L"Operación completada" : L"";
                canceling = false;
                const auto& dest = panes[done.remote];
                if (!dest.loading && (queue.empty() || queue.front().remote != done.remote ||
                    queue.front().name != done.name)) visit(done.remote, dest.path);
            }
        }
        if (!running && !queue.empty()) {
            running = manager_request(generation, queue.front());
            dispatched = GetTickCount64();
            if (!running) { status = L"No se pudo iniciar la operación"; queue.clear(); }
            dirty = true;
        }
        if (running) {
            const auto& r = queue.front();
            if (r.op == KR_FILE_GET || r.op == KR_FILE_BEGIN) {
                manager_progress(generation, progress);
            } else if (GetTickCount64() - dispatched > 30000) {
                running = false;
                queue.clear();
                status = L"Sin respuesta del equipo";
            }
            dirty = true;
        }
        if (dirty) redraw();
    }

#include "file_paint.inc"
#include "file_input.inc"
};
