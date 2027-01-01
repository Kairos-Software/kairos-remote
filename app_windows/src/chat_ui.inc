// Chat de sesión y previo. Los HWND y el historial pertenecen al hilo de interfaz.
std::wstring chatText(const char* text) {
    const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, nullptr, 0);
    if (n < 2) return {};
    std::wstring result(n, 0);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, &result[0], n);
    result.pop_back();
    return result;
}

// Entrada 056: barra de título oscura (Windows 10 2004+; antes no hace nada) y el ícono de Kairos Remote.
void kairosWindowFrame(HWND hwnd) {
    if (!hwnd) return;
    typedef HRESULT(WINAPI* SetAttribute)(HWND, DWORD, LPCVOID, DWORD);
    static HMODULE dwm = LoadLibraryW(L"dwmapi.dll");
    const auto set = dwm ? reinterpret_cast<SetAttribute>(reinterpret_cast<void*>(GetProcAddress(dwm, "DwmSetWindowAttribute")))
                         : nullptr;
    const BOOL dark = TRUE;
    if (set && FAILED(set(hwnd, 20, &dark, sizeof dark))) set(hwnd, 19, &dark, sizeof dark);  // DWMWA_USE_IMMERSIVE_DARK_MODE
    const HICON big = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
        GetSystemMetrics(SM_CXICON), GetSystemMetrics(SM_CYICON), LR_SHARED));
    const HICON smallIcon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1), IMAGE_ICON,
        GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    if (big) SendMessageW(hwnd, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(big));
    if (smallIcon) SendMessageW(hwnd, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(smallIcon));
}

// Entrada 058: confirmación con el diseño de Kairos Remote en lugar del cuadro estándar de Windows.
// Devuelve el índice del botón elegido o -1 (Esc, la X o cerrar). El último botón es el principal.
struct KairosAsk {
    std::wstring title, text;
    std::vector<std::wstring> buttons;
    bool danger = false;
    std::vector<RectF> boxes;
    int hover = -1, choice = -1;
    HWND window = nullptr;

    void layout(REAL w, REAL h, REAL u) {
        boxes.assign(buttons.size(), RectF());
        REAL right = w - 24 * u;
        for (size_t i = buttons.size(); i-- > 0;) {
            const REAL width = std::max(112.f * u, (buttons[i].size() * 8.2f + 44) * u);
            boxes[i] = RectF(right - width, h - 66 * u, width, 42 * u);
            right -= width + 10 * u;
        }
    }
    void paint(HDC dc, REAL w, REAL h) {
        const REAL u = escalaDe(window);
        layout(w, h, u);
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        LinearGradientBrush base(RectF(0, 0, w, h), rgb(0x0c203c), rgb(0x040a16), LinearGradientModeVertical);
        g.FillRectangle(&base, 0.f, 0.f, w, h);
        Pen glow(rgb(danger ? kRojo : accent(), 170), 2 * u);
        g.DrawLine(&glow, 0.f, 1 * u, w, 1 * u);
        cajaIcono(g, RectF(24 * u, 24 * u, 46 * u, 46 * u), danger ? IcoCruz : IcoDar, danger ? kRojo : accent());
        texto(g, title, L"Segoe UI", FontStyleBold, 18 * u, kTexto, RectF(86 * u, 22 * u, w - 110 * u, 28 * u),
              StringAlignmentNear, true);
        texto(g, text, L"Segoe UI", FontStyleRegular, 13.5f * u, kTenue,
              RectF(86 * u, 54 * u, w - 110 * u, h - 54 * u - 82 * u), StringAlignmentNear);
        for (size_t i = 0; i < buttons.size(); ++i) {
            const bool primary = i + 1 == buttons.size();
            botonMarca(g, boxes[i], buttons[i], primary ? (danger ? IcoCruz : IcoCheck) : IcoBack, primary,
                       hover == static_cast<int>(i), 13.5f * u);
        }
    }
    int hit(LPARAM lp) const {
        const REAL x = static_cast<short>(LOWORD(lp)), y = static_cast<short>(HIWORD(lp));
        for (size_t i = 0; i < boxes.size(); ++i) if (boxes[i].Contains(x, y)) return static_cast<int>(i);
        return -1;
    }
    static INT_PTR CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_INITDIALOG) SetWindowLongPtrW(hwnd, DWLP_USER, lp);
        auto* self = reinterpret_cast<KairosAsk*>(GetWindowLongPtrW(hwnd, DWLP_USER));
        if (!self) return FALSE;
        switch (msg) {
        case WM_INITDIALOG: {
            self->window = hwnd;
            kairosWindowFrame(hwnd);
            SetWindowTextW(hwnd, (L"Kairos Remote · " + self->title).c_str());
            for (HWND child = GetWindow(hwnd, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
                ShowWindow(child, SW_HIDE);
            const REAL u = escalaDe(hwnd);
            HWND owner = GetParent(hwnd);
            RECT area{};
            if (owner && IsWindowVisible(owner)) GetWindowRect(owner, &area);
            else SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
            const int w = static_cast<int>(480 * u), h = static_cast<int>(210 * u);
            SetWindowPos(hwnd, HWND_TOP, (area.left + area.right - w) / 2, (area.top + area.bottom - h) / 2, w, h, 0);
            SetFocus(hwnd);
            return FALSE;
        }
        case WM_ERASEBKGND: return TRUE;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            pintarCon(hwnd, dc, [self](HDC mem, REAL w, REAL h) { self->paint(mem, w, h); });
            EndPaint(hwnd, &ps);
            return TRUE;
        }
        case WM_MOUSEMOVE: {
            const int over = self->hit(lp);
            if (over != self->hover) { self->hover = over; InvalidateRect(hwnd, nullptr, FALSE); }
            return TRUE;
        }
        case WM_LBUTTONUP: {
            const int chosen = self->hit(lp);
            if (chosen >= 0) EndDialog(hwnd, chosen);
            return TRUE;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == IDOK) { EndDialog(hwnd, static_cast<INT_PTR>(self->buttons.size()) - 1); return TRUE; }
            if (LOWORD(wp) == IDCANCEL) { EndDialog(hwnd, -1); return TRUE; }
            return TRUE;  // los botones del recurso quedan ocultos
        case WM_CLOSE:
            EndDialog(hwnd, -1);
            return TRUE;
        }
        return FALSE;
    }
};

int kairosAsk(HWND owner, const std::wstring& title, const std::wstring& text, std::vector<std::wstring> buttons,
              bool danger = false) {
    KairosAsk ask;
    ask.title = title;
    ask.text = text;
    ask.buttons = std::move(buttons);
    ask.danger = danger;
    const INT_PTR result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(230), owner, KairosAsk::proc,
                                           reinterpret_cast<LPARAM>(&ask));
    return result >= 0 && result < static_cast<INT_PTR>(ask.buttons.size()) ? static_cast<int>(result) : -1;
}

// Globo de chat con los colores de Kairos (cabecera del chat).
void chatIcon(Graphics& g, REAL x, REAL y, REAL d) {
    GraphicsPath bubble;
    redondeado(bubble, x, y, d, d * .78f, d * .24f);
    PointF tail[] = {PointF(x + d * .22f, y + d * .74f), PointF(x + d * .16f, y + d), PointF(x + d * .46f, y + d * .76f)};
    bubble.AddPolygon(tail, 3);
    LinearGradientBrush fill(RectF(x, y, d, d), rgb(0x49f2f1), rgb(0x1f7bff), LinearGradientModeForwardDiagonal);
    g.FillPath(&fill, &bubble);
    SolidBrush dot(rgb(0x04203a));
    for (int i = 0; i < 3; ++i) g.FillEllipse(&dot, x + d * (.22f + i * .22f), y + d * .31f, d * .14f, d * .14f);
}

bool askConnectPassword(uint32_t code, std::string& password);  // dialogs.inc

// 056: contraseña escrita en Inicio para ese mismo ID (se usa y se borra del campo), como «Conectar» de Inicio.
bool takeHomePassword(uint32_t code, std::string& password) {
    password.clear();
    if (!destinationPassword || static_cast<uint32_t>(std::wcstoul(target.c_str(), nullptr, 10)) != code ||
        !GetWindowTextLengthW(destinationPassword)) return false;
    Password typed;
    if (!typed.read(destinationPassword) || !typed.size) return false;
    password.assign(typed.bytes, typed.size);
    SendMessageW(destinationPassword, EM_SETPASSWORDCHAR, L'•', 0);
    SetWindowTextW(destinationPassword, L"");
    SendMessageW(destinationPassword, EM_EMPTYUNDOBUFFER, 0, 0);
    return true;
}

std::wstring chatId(uint32_t code, const std::wstring& name) {
    if (!code) return name;
    const auto id = formatear_codigo(code);
    return name.empty() || name == id ? id : id + L" · " + name;
}

struct ChatWindow {
    HWND window = nullptr;
    uint32_t peer = 0, generation = 0;
    SessionId id{};
    bool receiver = false, started = false, retired = false, readPending = false;
    bool assisted = false, verified = false;  // 055: equipo asistido en la sesión; el relay verificó al técnico
    HWND dock = nullptr;  // 056: visor de la pestaña donde va anclado el chat de la sesión (técnico)
    uint32_t access = 0;  // 056: el relay avisó si el destino tiene contraseña (0 no se sabe, 1 no, 2 sí)
    bool connecting = false;  // 056: se apretó Conectar; el chat pasa a la pestaña al aceptarse
    bool incoming() const { return receiver || assisted; }
    ChatReminder reminder;
    unsigned unread = 0;
    std::wstring name, status, sender;
    struct Line { std::wstring text, date, time; bool own; };
    std::vector<Line> lines;
    RectF input, send, connect, closeBox;
    REAL offset = 0, maximum = 0;
    WNDPROC editProc = nullptr;
    HBRUSH brush = nullptr;
    bool previous() const { return generation == 0; }
    std::wstring title() const {
        // 055: quien recibe ve solo el nombre que eligió el técnico; el ID queda para los no verificados.
        if (incoming()) return (receiver ? L"Mensaje de " : L"Chat · ") + (name.empty() ? formatear_codigo(peer) : name);
        return L"Chat · " + chatId(peer, name);
    }
    std::wstring caption() const { return L"Kairos Remote · " + title(); }  // 056: barra de título
    bool docked() const { return dock && window && (GetWindowLongPtrW(window, GWL_STYLE) & WS_CHILD); }
    int dockedWidth() const {
        if (!docked() || !IsWindowVisible(window)) return 0;
        RECT r{};
        GetWindowRect(window, &r);
        return r.right - r.left;
    }
    // 056: el chat de la sesión ocupa la derecha del visor de su pestaña, debajo de la barra.
    void place() {
        if (!docked()) return;
        RECT rc{};
        GetClientRect(dock, &rc);
        const REAL u = escalaDe(dock);
        const int top = static_cast<int>(52 * u);
        const int width = std::max(std::min(static_cast<int>(360 * u), static_cast<int>(rc.right) / 2),
                                   std::min(static_cast<int>(300 * u), static_cast<int>(rc.right)));
        MoveWindow(window, rc.right - width, top, width, std::max(1, static_cast<int>(rc.bottom) - top), TRUE);
    }
    void attach() {
        LONG_PTR style = GetWindowLongPtrW(window, GWL_STYLE);
        style &= ~static_cast<LONG_PTR>(WS_POPUP | WS_CAPTION | WS_THICKFRAME | WS_SYSMENU | WS_MINIMIZEBOX |
                                        WS_MAXIMIZEBOX | DS_MODALFRAME);
        SetWindowLongPtrW(window, GWL_STYLE, style | WS_CHILD | WS_CLIPSIBLINGS);
        LONG_PTR ex = GetWindowLongPtrW(window, GWL_EXSTYLE);
        ex &= ~static_cast<LONG_PTR>(WS_EX_APPWINDOW | WS_EX_DLGMODALFRAME | WS_EX_WINDOWEDGE | WS_EX_TOPMOST);
        SetWindowLongPtrW(window, GWL_EXSTYLE, ex);
        SetParent(window, dock);
        SetWindowPos(window, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_FRAMECHANGED | SWP_NOACTIVATE);
        place();
    }
    void hide() {
        if (!window) return;
        ShowWindow(window, SW_HIDE);
        if (dock) InvalidateRect(dock, nullptr, FALSE);
    }
    bool seen() const {
        if (!window || IsIconic(window) || !IsWindowVisible(window)) return false;
        if (docked()) return IsWindowVisible(dock) && GetForegroundWindow() == g_principal;
        return GetForegroundWindow() == window;
    }
    std::wstring shownName() const { return name.empty() ? formatear_codigo(peer) : name; }
    // Marca de verificado: círculo cian con una tilde blanca, como las apps verificadas.
    static void verifiedMark(Graphics& g, REAL x, REAL cy, REAL d) {
        LinearGradientBrush fill(RectF(x, cy - d / 2, d, d), rgb(0x49f2f1), rgb(0x1f7bff), LinearGradientModeForwardDiagonal);
        g.FillEllipse(&fill, x, cy - d / 2, d, d);
        Pen tick(rgb(0xffffff), std::max(1.6f, d * .14f));
        tick.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        tick.SetLineJoin(LineJoinRound);
        const PointF points[] = {PointF(x + d * .27f, cy + d * .02f), PointF(x + d * .44f, cy + d * .19f),
                                 PointF(x + d * .74f, cy - d * .17f)};
        g.DrawLines(&tick, points, 3);
    }
    void destroy() {
        if (window) DestroyWindow(window);
        window = nullptr;
    }
    void badge(Graphics& g, RectF box, REAL u) const {
        if (!unread) return;
        RectF r(box.GetRight()-17*u, std::max(0.f, box.Y-5*u), 21*u, 18*u);
        SolidBrush fill(rgb(kRojo));
        g.FillEllipse(&fill, r);
        texto(g, unread > 99 ? L"99+" : std::to_wstring(unread), L"Segoe UI", FontStyleBold,
              10*u, 0xffffff, r, StringAlignmentCenter);
    }
    void layout(REAL w, REAL h, REAL u) {
        input = RectF(18*u, h-88*u, w-152*u, 51*u);
        send = RectF(w-122*u, h-88*u, 104*u, 51*u);
        connect = previous() && !receiver ? RectF(w-137*u, 18*u, 119*u, 37*u) : RectF();
        closeBox = docked() ? RectF(w-50*u, 18*u, 36*u, 36*u) : RectF();
    }
    std::wstring draft() const {
        wchar_t value[4001]{};
        if (window) GetDlgItemTextW(window, 202, value, 4001);
        std::wstring result;
        for (const wchar_t* p = value; *p; ++p) {
            if (*p == L'\r' && p[1] == L'\n') continue;
            result += *p;
        }
        return result;
    }
    static size_t count(const std::wstring& s) {
        return std::count_if(s.begin(), s.end(), [](wchar_t c){ return c < 0xdc00 || c > 0xdfff; });
    }
    void paint(HDC dc, REAL w, REAL h, REAL dpi) {
        const REAL u = std::max(.65f, std::min({dpi, w/372.f, h/315.f}));
        layout(w, h, u);
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        const wchar_t* font = L"Segoe UI";
        LinearGradientBrush base(RectF(0,0,w,h), rgb(0x0c203c), rgb(0x040a16), LinearGradientModeVertical);
        g.FillRectangle(&base, 0.f, 0.f, w, h);
        Pen divider(rgb(0x25405b), 1);
        g.DrawLine(&divider, 0.f, 72*u, w, 72*u);
        const REAL header = w - 38*u - connect.Width - closeBox.Width;
        const std::wstring kind = previous() ? L"CHAT PREVIO" : L"CHAT DE LA SESIÓN";
        chatIcon(g, 17*u, 10*u, 15*u);  // 056: identidad del chat de Kairos Remote
        if (incoming() && !verified) {
            texto(g, kind + L"   ·   SIN VERIFICAR   ·   ID " + formatear_codigo(peer), font, FontStyleBold, 11*u, kAmbar,
                  RectF(38*u, 9*u, header - 20*u, 20*u), StringAlignmentNear);
        } else texto(g, kind, font, FontStyleBold, 11*u, kAcento, RectF(38*u, 9*u, header - 20*u, 20*u), StringAlignmentNear);
        if (incoming()) {
            const std::wstring who = shownName();
            const REAL mark = verified ? 24*u : 0;
            const REAL size = ajustar(g, who, font, FontStyleBold, 17*u, header - mark);
            texto(g, who, font, FontStyleBold, size, kTexto, RectF(17*u, 28*u, header - mark, 32*u), StringAlignmentNear, true);
            if (verified) {
                const REAL width = std::min(header - mark, measureText(g, who, font, FontStyleBold, size).Width);
                verifiedMark(g, 17*u + width + 7*u, 44*u, 18*u);
            }
        } else texto(g, chatId(peer, name), font, FontStyleBold, 16*u, kTexto,
                     RectF(17*u, 28*u, header, 32*u), StringAlignmentNear, true);
        if (connect.Width) botonMarca(g, connect, L"Conectar", IcoFlecha, false, false, 13*u);
        if (docked()) botonMarca(g, closeBox, L"", IcoCruz, false, false, 13*u);
        const REAL top = 76*u, bottom = input.Y - 12*u, pad = 13*u;
        GraphicsState savedClip = g.Save();
        g.SetClip(RectF(0, top, w, bottom-top));
        if (lines.empty()) {
            texto(g, previous() ? L"Coordiná la conexión por chat.\nPodés conectarte sin esperar respuesta."
                                : L"Escribí para iniciar la conversación.",
                  font, FontStyleRegular, 15*u, kTenue, RectF(16*u, top, w-32*u, bottom-top), StringAlignmentCenter);
        }
        REAL y = bottom + offset;
        const REAL maxText = std::min(w*.76f, 590*u) - 2*pad;
        for (size_t index = lines.size(); index > 0; --index) {
            const auto& line = lines[index-1];
            RectF size;
            g.MeasureString(line.text.c_str(), -1, uiFont(font, FontStyleRegular, 15*u),
                            RectF(0, 0, maxText, 1000000.f), uiFormat(StringAlignmentNear), &size);
            const REAL bw = std::min(maxText, std::max(169*u, std::ceil(size.Width)+4*u)) + 2*pad;
            const REAL bh = std::ceil(size.Height) + 41*u;
            y -= bh + 10*u;
            if (y + bh >= top && y < bottom) {
                RectF r(line.own ? w-18*u-bw : 18*u, y, bw, bh);
                if (line.own) {
                    GraphicsPath path;
                    redondeado(path, r.X, y, bw, bh, 15*u);
                    LinearGradientBrush fill(r, rgb(0x49f2f1), rgb(0x38adff), LinearGradientModeHorizontal);
                    g.FillPath(&fill, &path);
                } else tarjetaVidrio(g, r, 15*u, 0x3c79ba);
                const auto color = line.own ? 0x07385au : kAcento;
                texto(g, line.own ? (sender.empty() ? std::wstring(L"Vos") : sender) : shownName(), font, FontStyleBold,
                      12*u, color, RectF(r.X+pad, y+6*u, bw-2*pad-48*u, 19*u), StringAlignmentNear, true);
                texto(g, line.time, font, FontStyleRegular, 11*u, line.own ? color : kTenue,
                      RectF(r.GetRight()-pad-45*u, y+6*u, 45*u, 19*u), StringAlignmentFar);
                texto(g, line.text, font, FontStyleRegular, 15*u, line.own ? 0x031c30 : kTexto,
                      RectF(r.X+pad, y+25*u, bw-2*pad, bh-34*u), StringAlignmentNear);
            }
            if (index == 1 || lines[index-2].date != line.date) {
                y -= 34*u;
                g.DrawLine(&divider, 22*u, y+17*u, w/2-55*u, y+17*u);
                g.DrawLine(&divider, w/2+55*u, y+17*u, w-22*u, y+17*u);
                texto(g, line.date, font, FontStyleBold, 11*u, kTenue, RectF(0,y,w,34*u), StringAlignmentCenter);
            }
        }
        maximum = std::max(0.f, top - y + offset);
        offset = std::min(maximum, offset);
        g.Restore(savedClip);
        if (maximum > 0) {
            const REAL thumb = std::max(18*u, (bottom-top)*(bottom-top)/(bottom-top+maximum));
            SolidBrush bar(rgb(kAcento, 135));
            g.FillRectangle(&bar, w-6*u, bottom-thumb-(bottom-top-thumb)*offset/maximum, 3*u, thumb);
        }
        fieldSurface(g, input, window && GetFocus() == GetDlgItem(window, 202));
        const auto length = count(draft());
        if (!window) texto(g, L"Escribí un mensaje…", font, FontStyleRegular, 14*u, kTenue,
                           RectF(input.X+pad, input.Y, input.Width-pad, input.Height), StringAlignmentNear);
        botonMarca(g, send, L"Enviar", IcoFlecha, true, false, 14*u, length > 2000);
        const auto hint = length >= 1800 ? std::to_wstring(length) + L" / 2000" :
                          status.empty() ? std::wstring(L"Enter para enviar   ·   Mayús + Enter para otra línea") : status;
        texto(g, hint, font, FontStyleRegular, 12*u, length > 2000 ? kRojo : kTenue,
              RectF(18*u, h-35*u, w-36*u, 32*u), StringAlignmentNear);
    }
    bool transmit(uint32_t op, const std::string& text = {}) {
        kr_msg_prechat m{};
        std::memcpy(m.id, id.data(), id.size());
        m.peer = peer;
        m.op = op;
        // 055: el nombre que eligió este equipo para el chat; el relay agrega la marca de verificado.
        const std::string own = chat_name();
        if (op == KR_PRE_OPEN || op == KR_PRE_MESSAGE) std::memcpy(m.name, own.data(), std::min(own.size(), sizeof m.name - 1));
        if (text.size() >= sizeof m.text) return false;
        std::memcpy(m.text, text.data(), text.size());
        return send_prechat(m);
    }
    void markRead() {
        if (readPending && transmit(KR_PRE_READ)) readPending = false;
        if (unread) {
            unread = 0;
            PostMessageW(g_principal, WM_APP_SESION, 10, 0);
        }
    }
    void show(bool incoming) {
        if (sender.empty()) sender = L"Vos · " + chatDisplayName();
        if (!window) {
            window = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(200),
                                        dock, proc, reinterpret_cast<LPARAM>(this));
            if (!window) return;
            if (dock) attach();
            else kairosWindowFrame(window);
        }
        SetWindowTextW(window, caption().c_str());
        if (docked()) {
            place();
            ShowWindow(window, SW_SHOWNA);
            InvalidateRect(dock, nullptr, FALSE);
            if (!incoming) {
                SetFocus(GetDlgItem(window, 202));
                markRead();
            } else if (GetForegroundWindow() != g_principal) {
                FLASHWINFO flash{sizeof flash, g_principal, FLASHW_TRAY, 4, 0};
                FlashWindowEx(&flash);
            } else if (seen()) markRead();
            InvalidateRect(window, nullptr, FALSE);
            return;
        }
        if (!incoming) {
            ShowWindow(window, IsIconic(window) ? SW_RESTORE : SW_SHOW);
            SetForegroundWindow(window);
            SetFocus(GetDlgItem(window, 202));
            markRead();
        } else {
            if (receiver || (!IsWindowVisible(window) && !IsIconic(window)))
                ShowWindow(window, SW_SHOWNOACTIVATE);
            if (receiver) SetWindowPos(window, HWND_TOPMOST, 0,0,0,0, SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
            if (GetForegroundWindow() != window || IsIconic(window)) {
                FLASHWINFO flash{sizeof flash, window, FLASHW_TRAY, 4, 0};
                FlashWindowEx(&flash);
            } else markRead();
        }
        InvalidateRect(window, nullptr, FALSE);
    }
    void append(const std::wstring& value, bool own) {
        SYSTEMTIME t{};
        GetLocalTime(&t);
        wchar_t day[16]{}, hour[12]{};
        swprintf_s(day, L"%02u/%02u/%04u", t.wDay, t.wMonth, t.wYear);
        swprintf_s(hour, L"%02u:%02u", t.wHour, t.wMinute);
        if (lines.size() >= 128) lines.erase(lines.begin());
        lines.push_back({value, day, hour, own});
        offset = 0;
        if (!own) {
            if (!seen()) ++unread;
            if (receiver) { reminder.received(GetTickCount64()); readPending = true; }
            show(true);
            if (receiver && window) SetTimer(window, 55, 1000, nullptr);
            PostMessageW(g_principal, WM_APP_SESION, 10, 0);
        }
        if (window) InvalidateRect(window, nullptr, FALSE);
    }
    void stopReminder() {
        reminder.stop();
        if (!window) return;
        KillTimer(window, 55);
        SetWindowPos(window, HWND_NOTOPMOST, 0,0,0,0, SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
    }
    void submit() {
        const auto value = draft();
        if (value.empty() || count(value) > 2000) return;
        const auto bytes = utf8(value);
        const bool ok = previous() ? transmit(started ? KR_PRE_MESSAGE : KR_PRE_OPEN, bytes)
                                   : send_chat(bytes, generation);
        if (ok) {
            started = true;
            stopReminder();
            status.clear();
            append(value, true);
            SetDlgItemTextW(window, 202, L"");
        } else status = L"No se pudo enviar. Verificá la conexión.";
        SetFocus(GetDlgItem(window, 202));
        InvalidateRect(window, nullptr, FALSE);
    }
    static LRESULT CALLBACK edit(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        auto* self = reinterpret_cast<ChatWindow*>(GetWindowLongPtrW(GetParent(hwnd), DWLP_USER));
        if (msg == WM_GETDLGCODE) return DLGC_WANTALLKEYS;
        if (msg == WM_CHAR && wp == VK_RETURN && GetKeyState(VK_SHIFT) >= 0) { self->submit(); return 0; }
        if (msg == WM_KEYDOWN && wp == VK_ESCAPE) { PostMessageW(self->window, WM_CLOSE, 0, 0); return 0; }
        if (msg == WM_MOUSEWHEEL) return SendMessageW(self->window, msg, wp, lp);
        if (msg == WM_SETFOCUS) self->markRead();
        const auto result = CallWindowProcW(self->editProc, hwnd, msg, wp, lp);
        if (msg == WM_PAINT && !GetWindowTextLengthW(hwnd) && GetFocus() != hwnd) {
            HDC dc = GetDC(hwnd);
            RECT rc{};
            GetClientRect(hwnd, &rc);
            const auto old = SelectObject(dc, reinterpret_cast<HFONT>(SendMessageW(hwnd, WM_GETFONT, 0, 0)));
            SetTextColor(dc, RGB(147,171,200));
            SetBkMode(dc, TRANSPARENT);
            DrawTextW(dc,L"Escribí un mensaje…",-1,&rc,DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
            SelectObject(dc,old);
            ReleaseDC(hwnd,dc);
        }
        return result;
    }
    static INT_PTR CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_INITDIALOG) SetWindowLongPtrW(hwnd, DWLP_USER, lp);
        auto* self = reinterpret_cast<ChatWindow*>(GetWindowLongPtrW(hwnd, DWLP_USER));
        return self ? self->handle(hwnd, msg, wp, lp) : FALSE;
    }
    INT_PTR handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
        case WM_INITDIALOG: {
            window = hwnd;
            brush = CreateSolidBrush(RGB(7,18,36));
            const HWND field = GetDlgItem(hwnd, 202);
            SetWindowLongPtrW(field, GWL_EXSTYLE, GetWindowLongPtrW(field,GWL_EXSTYLE) & ~WS_EX_CLIENTEDGE);
            SetWindowLongPtrW(field, GWL_STYLE, GetWindowLongPtrW(field,GWL_STYLE) & ~WS_BORDER);
            SendMessageW(field, EM_SETLIMITTEXT, 4000, 0);
            editProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(field, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(edit)));
            RECT work{};
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            const REAL u = escalaDe(hwnd);
            const int w = std::min<int>(work.right-work.left, static_cast<int>(400*u));  // 056: más compacto
            const int h = std::min<int>(work.bottom-work.top, static_cast<int>(500*u));
            SetWindowPos(hwnd, nullptr, (work.left+work.right-w)/2, (work.top+work.bottom-h)/2, w, h,
                         SWP_NOACTIVATE | SWP_NOZORDER);
            return TRUE;
        }
        case WM_GETMINMAXINFO:
            reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize = {320,330};
            return TRUE;
        case WM_SIZE: {
            if (wp == SIZE_MINIMIZED) return TRUE;
            const REAL w = LOWORD(lp), h = HIWORD(lp);
            const REAL u = std::max(.65f, std::min({escalaDe(hwnd), w/372.f, h/315.f}));
            layout(w,h,u);
            MoveWindow(GetDlgItem(hwnd,202), static_cast<int>(input.X+10*u), static_cast<int>(input.Y+6*u),
                       static_cast<int>(input.Width-20*u), static_cast<int>(input.Height-12*u), TRUE);
            InvalidateRect(hwnd,nullptr,FALSE);
            return TRUE;
        }
        case WM_CTLCOLOREDIT:
            SetTextColor(reinterpret_cast<HDC>(wp), RGB(238,246,255));
            SetBkColor(reinterpret_cast<HDC>(wp), RGB(7,18,36));
            return reinterpret_cast<INT_PTR>(brush);
        case WM_ACTIVATE:
            if (LOWORD(wp) != WA_INACTIVE && !HIWORD(wp)) markRead();
            break;
        case WM_TIMER:
            if (wp == 55 && reminder.due(GetTickCount64())) show(true);
            return TRUE;
        case WM_MOUSEWHEEL:
            offset = std::clamp(offset + GET_WHEEL_DELTA_WPARAM(wp)*.56f*escalaDe(hwnd), 0.f, maximum);
            InvalidateRect(hwnd, nullptr, FALSE);
            return TRUE;
        case WM_ERASEBKGND: return TRUE;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            pintarCon(hwnd, dc, [this,hwnd](HDC mem, REAL w, REAL h){ paint(mem,w,h,escalaDe(hwnd)); });
            EndPaint(hwnd, &ps);
            return TRUE;
        }
        case WM_LBUTTONUP: {
            const REAL x = LOWORD(lp), y = HIWORD(lp);
            if (closeBox.Width && closeBox.Contains(x,y)) { hide(); return TRUE; }
            if (send.Contains(x,y)) submit();
            else if (connect.Width && connect.Contains(x,y)) {
                // 056: con la contraseña escrita en Inicio entra directo; si el equipo tiene contraseña y no
                // estaba escrita, se pide; si no tiene, se espera a que el cliente acepte.
                std::string password;
                if (!takeHomePassword(peer, password) && access == 2 && !askConnectPassword(peer, password)) {
                    InvalidateRect(hwnd, nullptr, FALSE);
                    return TRUE;
                }
                const bool ok = openTab(peer, password.empty() ? nullptr : password.data(), password.size());
                if (!password.empty()) SecureZeroMemory(&password[0], password.size());
                if (ok) {
                    connecting = true;
                    hide();  // vuelve anclado a la pestaña cuando el cliente acepta
                    ShowWindow(g_principal, SW_RESTORE);
                    SetForegroundWindow(g_principal);
                } else status = L"No se pudo conectar. Probá de nuevo desde Inicio.";
                InvalidateRect(hwnd,nullptr,FALSE);
            } else if (input.Contains(x,y)) SetFocus(GetDlgItem(hwnd,202));
            return TRUE;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == 202) { InvalidateRect(hwnd, nullptr, FALSE); return TRUE; }
            if (LOWORD(wp) == IDOK) { submit(); return TRUE; }
            if (LOWORD(wp) != IDCANCEL) break;
            // Cerrar el aviso del asistido solo lo oculta.
            [[fallthrough]];
        case WM_CLOSE:
            hide();
            if (previous() && !receiver) {
                if (started) transmit(KR_PRE_CLOSE);
                retired = true;
                PostMessageW(g_principal, WM_APP_SESION, 9, 0);
            }
            return TRUE;
        case WM_DESTROY:
            if (brush) DeleteObject(brush);
            brush = nullptr;
            window = nullptr;
            break;
        }
        return FALSE;
    }
};

std::map<SessionId, std::unique_ptr<ChatWindow>> prechats;

void openPrechat(uint32_t code) {
    if (code == leer_vista().codigo) { feedback = L"Es el ID de este equipo."; return; }
    for (auto& item : prechats) if (!item.second->retired && !item.second->receiver && item.second->peer == code) {
        item.second->show(false);
        return;
    }
    SessionId id{};
    if (kr_random_bytes(id.data(), id.size()) != KR_OK || prechats.count(id) || prechats.size() >= 64) {
        feedback = L"No se pudo abrir otro chat.";
        return;
    }
    auto& chat = prechats[id];
    chat = std::make_unique<ChatWindow>();
    chat->id = id;
    chat->peer = code;
    chat->show(false);
}

// 056: al conectarse con un equipo con el que había un chat previo, la conversación pasa al chat de la pestaña.
bool takePrechatHistory(uint32_t peer, bool receiverSide, std::vector<ChatWindow::Line>& lines) {
    for (auto& item : prechats) {
        auto& chat = *item.second;
        if (chat.retired || chat.peer != peer || chat.receiver != receiverSide || (chat.lines.empty() && !chat.connecting)) continue;
        lines = chat.lines;
        chat.stopReminder();
        if (!receiverSide && chat.started) chat.transmit(KR_PRE_CLOSE);
        chat.hide();
        chat.retired = true;
        PostMessageW(g_principal, WM_APP_SESION, 9, 0);
        return true;
    }
    return false;
}

// 056: si la conexión pedida desde el chat no se concreta, el chat vuelve a mostrarse.
void restorePrechat(uint32_t peer) {
    for (auto& item : prechats) {
        auto& chat = *item.second;
        if (chat.retired || chat.receiver || chat.peer != peer || !chat.connecting) continue;
        chat.connecting = false;
        chat.status = L"La conexión no se concretó. Podés seguir chateando o volver a conectar.";
        chat.show(false);
    }
}

void processPrechat(WPARAM event) {
    if (event == 8) for (auto& item : prechats) {
        auto& chat = *item.second;
        if (chat.receiver) chat.retired = true;
        else {
            chat.started = false;
            chat.status = L"Se cortó la conexión. Volvé a enviar cuando se reconecte.";
            if (chat.window) InvalidateRect(chat.window, nullptr, FALSE);
        }
    }
    kr_msg_prechat message{};
    while (event == 7 && take_prechat(message)) {
        SessionId id{};
        std::memcpy(id.data(), message.id, id.size());
        if (message.op == KR_PRE_OPEN && !prechats.count(id) && prechats.size() < 64) {
            auto& chat = prechats[id];
            chat = std::make_unique<ChatWindow>();
            chat->id = id;
            chat->peer = message.peer;
            chat->receiver = chat->started = true;
        }
        const auto found = prechats.find(id);
        if (found == prechats.end()) continue;
        auto& chat = *found->second;
        if (chat.peer != message.peer || chat.retired) continue;
        if (*message.name) chat.name = chatText(message.name);
        if (message.op == KR_PRE_OPEN || message.op == KR_PRE_MESSAGE) chat.verified = message.verified == 1;
        switch (message.op) {
            case KR_PRE_OPEN: case KR_PRE_MESSAGE:
                chat.status.clear();
                chat.append(chatText(message.text), false);
                break;
            case KR_PRE_READ: chat.status = L"Leído"; break;
            case KR_PRE_DELIVERED:
                if (chat.status.empty()) chat.status = L"Entregado";
                chat.access = message.access;
                break;
            case KR_PRE_LIMIT: chat.status = L"Límite de mensajes. Probá más tarde."; break;
            case KR_PRE_CLOSE: case KR_PRE_UNAVAILABLE:
                chat.stopReminder();
                chat.started = false;
                if (chat.receiver) chat.retired = true;
                chat.status = L"Chat no disponible. Podés intentar conectarte.";
                break;
        }
        if (chat.window) InvalidateRect(chat.window, nullptr, FALSE);
    }
    for (auto it = prechats.begin(); it != prechats.end();) {
        if (!it->second->retired) { ++it; continue; }
        it->second->destroy();
        it = prechats.erase(it);
    }
}
