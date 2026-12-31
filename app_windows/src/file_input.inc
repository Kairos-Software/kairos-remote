void endEdit(bool accept) {
        if (!editing && !prompt) return;
        if (prompt == Replace) { cancel(); return; }
        const int action = editing ? editing : prompt;
        wchar_t text[MAX_PATH]{};
        if (editing) GetWindowTextW(editor, text, MAX_PATH);
        editing = prompt = 0;
        if (editor) ShowWindow(editor, SW_HIDE);
        SetFocus(hwnd);
        auto& p = panes[active];
        if (accept && action == Address) visit(active, text);
        else if (accept && !p.path.empty() && !p.loading) {
            std::vector<std::wstring> paths;
            if (action == NewFolder) paths.push_back(p.path);
            else for (int i = 0; i < p.count(); ++i) if (p.selected[i]) paths.push_back(p.full(i));
            if (action == Trash) enqueue(KR_FILE_TRASH, active != 0, paths, {});
            else if (!transfer::validName(text)) status = L"Nombre de Windows no válido";
            else enqueue(action == Rename ? KR_FILE_RENAME : KR_FILE_MKDIR, active != 0, paths, text);
        }
        redraw();
    }
    static LRESULT CALLBACK editProc(HWND child, UINT msg, WPARAM wp, LPARAM lp) {
        auto* self = reinterpret_cast<FileWindow*>(GetWindowLongPtrW(GetParent(child), GWLP_USERDATA));
        if (!self) return DefWindowProcW(child, msg, wp, lp);
        if (msg == WM_KEYDOWN && (wp == VK_RETURN || wp == VK_ESCAPE)) {
            self->endEdit(wp == VK_RETURN);
            return 0;
        }
        if (msg == WM_CHAR && (wp == VK_RETURN || wp == VK_ESCAPE)) return 0;
        return CallWindowProcW(self->oldEdit, child, msg, wp, lp);
    }
    void positionEdit() {
        if (!editing || !editor) return;
        RectF box = editing == Address ? panes[active].address : editBox;
        if (editing == Address) box.Width -= 32;
        MoveWindow(editor, static_cast<int>((box.X + 4) * scale), static_cast<int>((box.Y + 5) * scale),
                   static_cast<int>((box.Width - 8) * scale), static_cast<int>((box.Height - 8) * scale), TRUE);
    }
    void startEdit(int action) {
        auto& p = panes[active];
        if (action != Address && (p.path.empty() || p.loading || !p.error.empty())) {
            status = L"Abrí una carpeta antes de modificarla";
            redraw();
            return;
        }
        if ((action == Rename && p.marked() != 1) || (action == Trash && !p.marked())) {
            status = action == Rename ? L"Seleccioná un solo elemento" : L"Seleccioná los elementos a eliminar";
            redraw();
            return;
        }
        std::wstring value = p.path;
        if (action != Address) {
            prompt = action;
            question = std::wstring(active ? L"Equipo remoto   ·   " : L"Este equipo   ·   ") + p.path;
            value.clear();
            if (action == Rename || action == Trash) {
                for (int i = 0; i < p.count(); ++i) if (p.selected[i]) { value = p.rows[i].name; break; }
                if (action == Trash) question = std::wstring(active ? L"Remoto   ·   " : L"Local   ·   ") +
                    (p.marked() == 1 ? value : std::to_wstring(p.marked()) + L" elementos");
            }
        }
        redraw();
        UpdateWindow(hwnd);
        if (action == Trash) return;
        editing = action;
        if (!editor) {
            editor = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 1, 1,
                                     hwnd, nullptr, GetModuleHandleW(nullptr), nullptr);
            oldEdit = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(editor, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(editProc)));
            field = CreateSolidBrush(RGB(5, 17, 35));
        }
        HFONT next = CreateFontW(-static_cast<int>(15 * scale), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                  DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
        SendMessageW(editor, WM_SETFONT, reinterpret_cast<WPARAM>(next), TRUE);
        if (font) DeleteObject(font);
        font = next;
        SendMessageW(editor, EM_LIMITTEXT, action == Address ? MAX_PATH - 1 : 255, 0);
        SetWindowTextW(editor, value.c_str());
        positionEdit();
        ShowWindow(editor, SW_SHOW);
        SetFocus(editor);
        SendMessageW(editor, EM_SETSEL, 0, -1);
    }
    void dropdown() {
        auto& p = panes[active];
        auto paths = p.roots;
        paths.insert(paths.end(), p.history.begin(), p.history.end());
        HMENU pathMenu = CreatePopupMenu();
        AppendMenuW(pathMenu, MF_STRING, 1, L"Inicio");
        for (size_t i = 0; i < paths.size(); ++i) {
            if (!i || i == p.roots.size()) AppendMenuW(pathMenu, MF_SEPARATOR, 0, nullptr);
            auto title = paths[i];
            for (size_t at = 0; (at = title.find(L'&', at)) != title.npos; at += 2) title.insert(at, 1, L'&');
            AppendMenuW(pathMenu, MF_STRING, 2 + i, title.c_str());
        }
        POINT pt{static_cast<LONG>(p.address.X * scale), static_cast<LONG>(p.address.GetBottom() * scale)};
        ClientToScreen(hwnd, &pt);
        const int n = TrackPopupMenu(pathMenu, TPM_RETURNCMD | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd, nullptr);
        DestroyMenu(pathMenu);
        if (hwnd && n > 0) visit(active, n == 1 ? L"" : paths[n - 2]);
    }
    void action(int id) {
        auto& p = panes[active];
        switch (id) {
        case Back: if (!p.back.empty()) visit(active, p.back.back(), true); break;
        case Up: visit(active, transfer::parentOf(p.path)); break;
        case Home: visit(active, {}); break;
        case Refresh: visit(active, p.error.empty() ? p.path : p.pending); break;
        case Upload: case Download: copy(id == Upload ? 0 : 1); break;
        case Menu: dropdown(); break;
        case NewFolder: case Rename: case Address: case Trash: startEdit(id); break;
        case Close: SendMessageW(hwnd, WM_CLOSE, 0, 0); break;
        case Cancel: cancel(); break;
        case All: all = !all; break;
        case Replace: answer(KR_FILE_REPLACE); break;
        case Skip: answer(KR_FILE_SKIP); break;
        case Keep: answer(KR_FILE_KEEP); break;
        case Confirm: case Dismiss: endEdit(id == Confirm); break;
        }
        redraw();
    }
    void enter(Panel& p) {
        if (!p.loading && p.focus >= 0 && p.focus < p.count() && p.rows[p.focus].kind != transfer::File)
            visit(active, p.full(p.focus));
    }
    void key(WPARAM keyCode) {
        auto& p = panes[active];
        if (prompt) {
            if (keyCode == VK_ESCAPE) endEdit(false);
            return;
        }
        const bool ctrl = GetKeyState(VK_CONTROL) < 0;
        switch (keyCode) {
        case VK_TAB: active = 1 - active; break;
        case VK_BACK: action(Up); break;
        case VK_F5: action(Refresh); break;
        case VK_F2: action(Rename); break;
        case VK_DELETE: action(Trash); break;
        case VK_RETURN: enter(p); break;
        case VK_ESCAPE: if (!dropped.empty()) dropped.clear(); else action(Close); break;
        case 'L': if (ctrl) action(Address); break;
        case 'A': if (ctrl) p.selected.assign(p.rows.size(), true); break;
        case VK_UP: case VK_DOWN: case VK_HOME: case VK_END: case VK_PRIOR: case VK_NEXT: {
            const int step = keyCode == VK_PRIOR || keyCode == VK_NEXT ? p.visible : 1;
            const int next = keyCode == VK_HOME ? 0 : keyCode == VK_END ? p.count() - 1 :
                p.focus + (keyCode == VK_UP || keyCode == VK_PRIOR ? -step : step);
            p.select(std::max(0, std::min(next, p.count() - 1)), false, GetKeyState(VK_SHIFT) < 0);
            break;
        }
        }
        redraw();
    }
    void press(PointF pt, WPARAM keys, bool twice) {
        if (editing == Address) endEdit(false);
        if (!editing) SetFocus(hwnd);
        for (const auto hit : hits) if (hit.box.Contains(pt)) {
            if (hit.side >= 0) active = hit.side;
            action(hit.action);
            return;
        }
        if (prompt) return;
        for (int side = 0; side < 2; ++side) {
            auto& p = panes[side];
            if (!p.card.Contains(pt)) continue;
            active = side;
            if (p.loading) break;
            if (p.track.Contains(pt)) {
                scrolling = side;
                grab = p.thumb.Contains(pt) ? pt.Y - p.thumb.Y : p.thumb.Height / 2;
                SetCapture(hwnd);
                motion(pt);
            } else if (p.header.Contains(pt)) {
                for (int i = 0; i < 4; ++i) if (pt.X >= p.columns[i] && pt.X < p.columns[i + 1]) {
                    p.descending = p.column == i && !p.descending;
                    p.column = i;
                    p.sortRows();
                    break;
                }
            } else if (p.list.Contains(pt)) {
                const int index = p.first + static_cast<int>((pt.Y - p.list.Y) / rowHeight);
                if (index >= p.count() || index >= p.first + p.visible) { p.selected.assign(p.rows.size(), false); break; }
                if (!(keys & (MK_CONTROL | MK_SHIFT)) && p.selected[index] && !twice) p.focus = index;
                else p.select(index, (keys & MK_CONTROL) != 0, (keys & MK_SHIFT) != 0);
                if (twice) enter(p);
                else if (!(keys & (MK_CONTROL | MK_SHIFT))) {
                    dragging = side;
                    moved = false;
                    down = pt;
                    SetCapture(hwnd);
                }
            }
        }
        redraw();
    }
    void motion(PointF pt) {
        mouse = pt;
        if (scrolling >= 0) {
            auto& p = panes[scrolling];
            const REAL distance = p.track.Height - p.thumb.Height;
            if (distance > 0) p.first = static_cast<int>(p.limit() * std::clamp((pt.Y - p.track.Y - grab) / distance, 0.f, 1.f) + .5f);
        }
        if (dragging >= 0 && (std::abs(pt.X - down.X) > 4 || std::abs(pt.Y - down.Y) > 4)) moved = true;
        redraw();
    }
    static LRESULT CALLBACK procedure(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_NCCREATE) {
            auto* self = static_cast<FileWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->hwnd = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        auto* self = reinterpret_cast<FileWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (!self) return DefWindowProcW(window, msg, wp, lp);
        auto hold = self->shared_from_this();
        return self->message(window, msg, wp, lp);
    }
    LRESULT message(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
        const PointF pt(static_cast<short>(LOWORD(lp)) / scale, static_cast<short>(HIWORD(lp)) / scale);
        switch (msg) {
        case WM_GETMINMAXINFO: {
            auto& minSize = reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize;
            minSize.x = 764;
            minSize.y = 510;
            return 0;
        }
        case WM_ERASEBKGND: return 1;
        case WM_SIZE: redraw(); return 0;
        case WM_DPICHANGED: {
            const auto r = reinterpret_cast<RECT*>(lp);
            SetWindowPos(window, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            auto dc = BeginPaint(window, &ps);
            pintarCon(window, dc, [&](HDC back, REAL w, REAL h) { paint(back, w, h, escalaDe(window)); });
            EndPaint(window, &ps);
            if (editing) positionEdit();
            return 0;
        }
        case WM_CTLCOLOREDIT:
            SetTextColor(reinterpret_cast<HDC>(wp), RGB(233, 247, 255));
            SetBkColor(reinterpret_cast<HDC>(wp), RGB(5, 17, 35));
            return reinterpret_cast<LRESULT>(field);
        case WM_TIMER: tick(); return 0;
        case WM_KEYDOWN: key(wp); return 0;
        case WM_LBUTTONDOWN: case WM_LBUTTONDBLCLK: press(pt, wp, msg == WM_LBUTTONDBLCLK); return 0;
        case WM_MOUSEMOVE: motion(pt); return 0;
        case WM_LBUTTONUP:
            if (dragging >= 0) {
                if (moved && panes[1 - dragging].card.Contains(pt)) copy(dragging);
                else if (!moved) panes[dragging].select(panes[dragging].focus, false, false);
            }
            if (GetCapture() == window) ReleaseCapture();
            return 0;
        case WM_CAPTURECHANGED: dragging = scrolling = -1; moved = false; redraw(); return 0;
        case WM_MOUSEWHEEL: {
            POINT point{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
            ScreenToClient(window, &point);
            for (auto& p : panes) if (!prompt && p.card.Contains(point.x / scale, point.y / scale)) {
                p.first = std::clamp(p.first - 3 * GET_WHEEL_DELTA_WPARAM(wp) / WHEEL_DELTA, 0, p.limit());
                redraw();
            }
            return 0;
        }
        case WM_DROPFILES: {
            auto drop = reinterpret_cast<HDROP>(wp);
            POINT point{};
            DragQueryPoint(drop, &point);
            std::vector<std::wstring> paths;
            const auto count = DragQueryFileW(drop, 0xffffffff, nullptr, 0);
            if (!prompt && count <= transfer::maxEntries && panes[1].card.Contains(point.x / scale, point.y / scale)) {
                for (UINT i = 0; i < count; ++i) {
                    wchar_t path[MAX_PATH]{};
                    if (DragQueryFileW(drop, i, nullptr, 0) >= MAX_PATH || !DragQueryFileW(drop, i, path, MAX_PATH)) {
                        paths.clear(); break;
                    }
                    paths.emplace_back(path);
                }
            }
            DragFinish(drop);
            if (!paths.empty()) acceptDrop(std::move(paths));
            return 0;
        }
        case WM_CLOSE:
            if (editing || prompt) endEdit(false);
            if (!queue.empty() || !dropped.empty()) cancel();
            ShowWindow(window, SW_HIDE);
            return 0;
        case WM_NCDESTROY:
            SetWindowLongPtrW(window, GWLP_USERDATA, 0);
            hwnd = editor = nullptr;
            if (font) DeleteObject(font);
            if (field) DeleteObject(field);
            font = nullptr;
            field = nullptr;
            break;
        }
        return DefWindowProcW(window, msg, wp, lp);
    }
    void open(const EstadoSesion& state, const std::wstring& peer) {
        if (!manager_allowed(state) || state.rol != Rol::Viendo) return;
        if (!hwnd) {
            generation = state.generation;
            wchar_t machine[MAX_COMPUTERNAME_LENGTH + 1]{};
            DWORD n = MAX_COMPUTERNAME_LENGTH + 1;
            GetComputerNameW(machine, &n);
            panes[0].device = machine;
            panes[0].code = formatear_codigo(leer_vista().codigo);
            panes[1].device = peer;
            panes[1].code = formatear_codigo(state.otro);
            WNDCLASSW wc{};
            wc.style = CS_DBLCLKS;
            wc.lpfnWndProc = procedure;
            wc.hInstance = GetModuleHandleW(nullptr);
            wc.lpszClassName = L"KairosRemote.Gestor";
            wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            wc.hIcon = reinterpret_cast<HICON>(GetClassLongPtrW(g_principal, GCLP_HICON));
            RegisterClassW(&wc);
            RECT work{};
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            const auto w = std::min<LONG>(work.right - work.left, static_cast<LONG>(1390 * escalaDe(g_principal)));
            const auto h = std::min<LONG>(work.bottom - work.top, static_cast<LONG>(800 * escalaDe(g_principal)));
            const auto title = L"Archivos · " + peer + L" · Kairos Remote";
            if (!CreateWindowExW(WS_EX_ACCEPTFILES, wc.lpszClassName, title.c_str(), WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                                 (work.left + work.right - w) / 2, (work.top + work.bottom - h) / 2, w, h,
                                 nullptr, nullptr, wc.hInstance, this)) return;
            SetTimer(hwnd, 1, 125, nullptr);
            visit(0, {});
            visit(1, {});
        }
        ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOW);
        SetForegroundWindow(hwnd);
    }
