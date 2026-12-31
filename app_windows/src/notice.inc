const wchar_t* desktopConsent(const EstadoSesion& s) {
    if (!(s.permisos & KR_PERM_CONTROL)) return nullptr;
    const bool privacy = (s.features & KR_FEATURE_PRIVACY) && groups[Privacy].fields[privacyModeField].value;
    if (s.features & KR_FEATURE_SYSTEM)
        return privacy ? L"Podrá ocultar la pantalla, bloquear el equipo y cerrar sesión en Windows."
                       : L"Podrá bloquear el equipo y cerrar sesión en Windows.";
    return privacy ? L"Podrá ocultar la pantalla y bloquear el teclado y el mouse locales." : nullptr;
}

// Una barra de asistencia permanente y una solicitud por vez, sin tapar los controles de corte.
struct Notice {
    struct Action { uint32_t id; int type; RectF box; };
    std::vector<Action> actions;
    std::vector<EstadoSesion> people;
    HWND g_aviso = nullptr;
    int modoAviso = 0, hoverAviso = 0;
    uint32_t noticeGeneration = 0;
    bool grantFiles = false, avisoChico = false;
    RectF avisoSi, avisoNo, avisoVer, avisoOcultar, shareChat, shareFiles, allowFiles;
    static constexpr UINT_PTR kTimerOcultarAviso = 51;

void dibujarAviso(HDC hdc, REAL W, REAL H) {
    const auto& s = people.front();
    const REAL u = std::min(escalaDe(g_aviso), W / (modoAviso == 1 ? 500.f : avisoChico ? 340.f : 680.f));
    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    SolidBrush fondo(rgb(0x050d1c));
    g.FillRectangle(&fondo, 0.f, 0.f, W, H);
    const uint32_t tinte = modoAviso == 2 ? kRojo : accent();
    tarjetaVidrio(g, RectF(0.5f, 0.5f, W - 1.f, H - 1.f), 12.f * u, tinte, true);
    const wchar_t* f = L"Segoe UI";
    const REAL m = 18.f * u;
    avisoSi = avisoNo = avisoVer = avisoOcultar = RectF();
    shareFiles = shareChat = allowFiles = RectF();
    actions.clear();
    if (modoAviso == 2 && people.size() > 1) {
        texto(g, L"Compartiendo tu pantalla", f, FontStyleBold, 15 * u, kTexto,
              RectF(m, 0, W - 200 * u, 48 * u), StringAlignmentNear);
        avisoSi = RectF(W - 162 * u, 8 * u, 144 * u, 32 * u);
        botonMarca(g, avisoSi, L"Cortar todas", IcoCruz, false, hoverAviso == 1, 13 * u);
        const REAL row = (H - 52 * u) / static_cast<REAL>(people.size());
        REAL y = 48 * u;
        for (const auto& person : people) {
            const REAL bh = std::min(row - 2 * u, 32 * u);
            const REAL font = std::min(13 * u, bh * .57f);
            REAL right = W - m;
            auto action = [&](int type, const wchar_t* text, Ico icon, REAL width) {
                right -= width * u;
                RectF r(right, y + (row - bh) / 2, width * u, bh);
                actions.push_back({person.generation, type, r});
                botonMarca(g, r, text, icon, false, false, font);
                right -= 8 * u;
            };
            action(1, L"Cortar", IcoCruz, 100);
            if (files_allowed(person)) action(7, L"Archivos", IcoCopiar, 108);
            if (chat_allowed(person)) {
                action(6, L"Chat", IcoDar, 80);
                auto found = views.find(person.generation);
                if (found != views.end()) found->second->chat.badge(g, RectF(right+8*u, y, 80*u, bh), u);
            }
            SolidBrush red(rgb(kRojo));
            g.FillEllipse(&red, m, y + row / 2 - 4 * u, 8 * u, 8 * u);
            texto(g, person.quien, f, FontStyleBold, font, kTexto,
                  RectF(m + 18 * u, y, right - m - 20 * u, row), StringAlignmentNear);
            y += row;
        }
        return;
    }
    if (modoAviso == 2 && avisoChico) {
        // Pastilla: sigue indicando que hay una sesión; un clic la vuelve a abrir.
        const REAL d = 9.f * u, cy = H / 2;
        SolidBrush punto(rgb(kRojo));
        g.FillEllipse(&punto, 12.f * u, cy - d / 2, d, d);
        texto(g, (s.permisos & KR_PERM_CONTROL) ? L"Recibiendo Asistencia Técnica · Mostrar Opciones" : L"Compartiendo pantalla · Mostrar Opciones", f,
              FontStyleBold, 12.f * u, kTexto, RectF(12.f * u + d + 8.f * u, 0, W - 30.f * u - d, H),
              StringAlignmentNear);
        auto found = views.find(s.generation);
        if (found != views.end()) found->second->chat.badge(g, RectF(0, 6*u, W-7*u, H-6*u), u);
        avisoOcultar = RectF(0, 0, W, H);  // toda la pastilla
        return;
    }
    if (modoAviso == 1) {
        const REAL ic = 42.f * u;
        cajaIcono(g, RectF(m, m, ic, ic), IcoDar, accent());
        const REAL tx = m + ic + 14.f * u;
        texto(g, L"Solicitud de asistencia", f, FontStyleBold, 18.f * u, kTexto, RectF(tx, m - 2.f * u, W - tx - m, 26.f * u),
              StringAlignmentNear);
        texto(g, L"Este técnico necesita tu autorización.", f, FontStyleRegular, 12.5f * u, kTenue,
              RectF(tx, m + 24.f * u, W - tx - m, 20.f * u), StringAlignmentNear);
        const REAL y = m + ic + 16.f * u;
        texto(g, s.quien.empty() ? L"Un técnico" : s.quien, f, FontStyleBold, 16.f * u, kAcento,
              RectF(m, y, W - m * 2, 26.f * u), StringAlignmentNear);
        const wchar_t* scope = !(s.permisos & KR_PERM_CONTROL) ? L"quiere ver tu pantalla." :
            (s.features & KR_FEATURE_SETTINGS) ? L"quiere ver y controlar el equipo y cambiar ajustes." :
                                                L"quiere ver tu pantalla y controlar el equipo.";
        texto(g, scope, f, FontStyleRegular, ajustar(g,scope,f,FontStyleRegular,13.5f*u,W-2*m), kTexto,
              RectF(m, y + 26.f * u, W - m * 2, 22.f * u), StringAlignmentNear);
        texto(g, (s.permisos & KR_PERM_CLIPBOARD) ? L"Al aceptar también compartís el texto del portapapeles." : L"Podés finalizar en cualquier momento.", f, FontStyleRegular, 12.f * u, kTenue,
              RectF(m, y + 50.f * u, W - m * 2, 20.f * u), StringAlignmentNear);
        const auto consent = desktopConsent(s);
        if (consent) texto(g, consent, f, FontStyleRegular, 12.f * u, kTexto,
                           RectF(m, y + 72.f * u, W - m * 2, 20.f * u), StringAlignmentNear);
        if (s.permisos & KR_PERM_FILES) {
            allowFiles = RectF(m, y + (consent ? 96.f : 74.f) * u, W - m * 2, 32.f * u);
            const bool manage = (s.features & KR_FEATURE_FILEMANAGER) != 0;
            botonMarca(g, allowFiles, manage ? (grantFiles ? L"Leer, modificar y eliminar archivos · Sí" :
                                                L"Leer, modificar y eliminar archivos · No") :
                       (grantFiles ? L"Transferir archivos · Sí" : L"Transferir archivos · No"),
                       grantFiles ? IcoCheck : IcoCandado, grantFiles, hoverAviso == 5, 13.f * u);
        }
        const REAL hb = 42.f * u, bw = (W - m * 2 - 24.f * u) / 3, yb = H - m - hb;
        avisoNo = RectF(m, yb, bw, hb);
        avisoVer = RectF(m + bw + 12.f * u, yb, bw, hb);
        avisoSi = RectF(W - m - bw, yb, bw, hb);
        const bool suggestControl = groups[Security].fields[2].value && (s.permisos & KR_PERM_CONTROL);
        botonMarca(g, avisoVer, L"Solo ver", IcoEquipo, !suggestControl, hoverAviso == 3, 14.f * u);
        botonMarca(g, avisoNo, L"Rechazar", IcoCruz, false, hoverAviso == 2, 14.f * u);
        botonMarca(g, avisoSi, L"Aceptar", IcoCheck, suggestControl, hoverAviso == 1, 14.f * u);
    } else if (modoAviso == 2) {
        const REAL d = 10.f * u, cy = H / 2;
        SolidBrush halo(rgb(kRojo, 60));
        g.FillEllipse(&halo, m - d * .5f, cy - d, d * 2, d * 2);
        SolidBrush punto(rgb(kRojo));
        g.FillEllipse(&punto, m, cy - d / 2, d, d);
        const REAL bw = 112.f * u, hb = H - 22.f * u;
        avisoSi = RectF(W - m - bw, (H - hb) / 2, bw, hb);
        avisoOcultar = RectF(avisoSi.X - bw - 8.f * u, avisoSi.Y, bw, hb);
        REAL textoFin = avisoOcultar.X;
        if (chat_allowed(s)) {
            textoFin -= 90.f * u;
            shareChat = RectF(textoFin, avisoSi.Y, 82.f * u, hb);
            botonMarca(g, shareChat, L"Chat", IcoDar, false, hoverAviso == 6, 13.f * u);
            auto found = views.find(s.generation);
            if (found != views.end()) found->second->chat.badge(g, shareChat, u);
        }
        if (files_allowed(s)) {
            textoFin -= 150.f * u;
            shareFiles = RectF(textoFin, avisoSi.Y, 142.f * u, hb);
            botonMarca(g, shareFiles, L"Enviar archivo", IcoCopiar, false, hoverAviso == 7, 13.f * u);
        }
        const REAL tx = m + d + 12.f * u;
        texto(g, (s.permisos & KR_PERM_CONTROL) ? L"Controlando este equipo" : L"Compartiendo tu pantalla con", f, FontStyleRegular, 11.5f * u, kTenue,
              RectF(tx, cy - 19.f * u, textoFin - tx - 8.f * u, 18.f * u), StringAlignmentNear);
        texto(g, s.quien.empty() ? L"el técnico" : s.quien, f, FontStyleBold, 14.f * u, kTexto,
              RectF(tx, cy - 1.f * u, textoFin - tx - 8.f * u, 22.f * u), StringAlignmentNear);
        botonMarca(g, avisoOcultar, L"Ocultar", IcoBack, false, hoverAviso == 4, 13.f * u);
        botonMarca(g, avisoSi, L"Finalizar", IcoCruz, false, hoverAviso == 1, 13.f * u);
    }
}

void tamanoAviso(HWND hwnd, bool chico) {
    avisoChico = chico;
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    const REAL u = std::min(escalaDe(g_principal), (area.right - area.left) / (modoAviso == 1 ? 500.f : 680.f));
    const int w = std::min<int>(area.right - area.left, static_cast<int>((chico ? 340.f : 790.f) * u)), h = static_cast<int>((chico ? 30.f : 66.f) * u);
    SetWindowPos(hwnd, HWND_TOPMOST, area.left + (area.right - area.left - w) / 2, area.top + static_cast<int>(6 * u), w,
                 h, SWP_NOACTIVATE);
    hoverAviso = 0;
    InvalidateRect(hwnd, nullptr, FALSE);
}

static LRESULT CALLBACK procAviso(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) SetWindowLongPtrW(hwnd, GWLP_USERDATA,
        reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto* self = reinterpret_cast<Notice*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!self) return DefWindowProcW(hwnd, msg, wp, lp);
    return self->message(hwnd, msg, wp, lp);
}

void act(uint32_t id, int type) {
    if (type == 1) { terminar_sesion(id); return; }
    auto found = views.find(id);
    if (found == views.end()) return;
    auto ui = found->second;
    if (type == 6) ui->showChat(false);
    if (type == 7) ui->selectFiles(g_aviso, id);
}

LRESULT message(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_TIMER:
            if (wp == kTimerOcultarAviso) {
                KillTimer(hwnd, kTimerOcultarAviso);
                POINT c;
                RECT rc;
                GetCursorPos(&c);
                GetWindowRect(hwnd, &rc);
                if (modoAviso == 2 && !avisoChico && people.size() == 1) {
                    if (PtInRect(&rc, c)) SetTimer(hwnd, kTimerOcultarAviso, 2000, nullptr);  // lo están usando
                    else tamanoAviso(hwnd, true);
                }
            }
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            pintarCon(hwnd, hdc, [this](HDC dc, REAL w, REAL h) { dibujarAviso(dc, w, h); });
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_NCHITTEST: {
            // Se puede arrastrar desde cualquier parte que no sea un botón.
            POINT p = {static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
            ScreenToClient(hwnd, &p);
            const REAL x = static_cast<REAL>(p.x), y = static_cast<REAL>(p.y);
            for (const auto& a : actions) if (a.box.Contains(x, y)) return HTCLIENT;
            return avisoSi.Contains(x, y) || avisoNo.Contains(x, y) || avisoVer.Contains(x, y) ||
                   shareChat.Contains(x, y) || shareFiles.Contains(x, y) || allowFiles.Contains(x, y) ||
                   avisoOcultar.Contains(x, y) ? HTCLIENT : HTCAPTION;
        }
        case WM_MOUSEMOVE: {
            const REAL x = static_cast<REAL>(static_cast<short>(LOWORD(lp)));
            const REAL y = static_cast<REAL>(static_cast<short>(HIWORD(lp)));
            const int nuevo = avisoSi.Contains(x, y) ? 1 : avisoNo.Contains(x, y) ? 2 : avisoVer.Contains(x, y) ? 3 :
                              avisoOcultar.Contains(x, y) ? 4 : allowFiles.Contains(x, y) ? 5 :
                              shareChat.Contains(x, y) ? 6 : shareFiles.Contains(x, y) ? 7 : 0;
            if (nuevo != hoverAviso) {
                hoverAviso = nuevo;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&t);
            return 0;
        }
        case WM_MOUSELEAVE:
            hoverAviso = 0;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT && hoverAviso != 0) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_LBUTTONUP: {
            const REAL x = static_cast<REAL>(static_cast<short>(LOWORD(lp)));
            const REAL y = static_cast<REAL>(static_cast<short>(HIWORD(lp)));
            for (const auto& a : actions) if (a.box.Contains(x, y)) { act(a.id, a.type); return 0; }
            if (modoAviso == 1 && allowFiles.Contains(x, y)) {
                grantFiles = !grantFiles;
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (modoAviso == 2 && shareChat.Contains(x, y)) act(noticeGeneration, 6);
            else if (modoAviso == 2 && shareFiles.Contains(x, y)) act(noticeGeneration, 7);
            else if (modoAviso == 1 && avisoSi.Contains(x, y))
                responder_solicitud(grantFiles ? kSessionPermissions :
                                     kSessionPermissions & ~static_cast<uint32_t>(KR_PERM_FILES), noticeGeneration);
            else if (modoAviso == 1 && avisoVer.Contains(x, y)) responder_solicitud(KR_PERM_VIEW, noticeGeneration);
            else if (modoAviso == 1 && avisoNo.Contains(x, y)) responder_solicitud(0, noticeGeneration);
            else if (modoAviso == 2 && avisoChico && avisoOcultar.Contains(x, y)) {
                tamanoAviso(hwnd, false);
                SetTimer(hwnd, kTimerOcultarAviso, 5000, nullptr);
            } else if (modoAviso == 2 && avisoOcultar.Contains(x, y)) tamanoAviso(hwnd, true);
            else if (modoAviso == 2 && avisoSi.Contains(x, y)) for (const auto& person : people) terminar_sesion(person.generation);
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE && modoAviso == 1) responder_solicitud(0, noticeGeneration);  // Esc nunca acepta
            return 0;
        case WM_CLOSE:
            if (modoAviso == 1) responder_solicitud(0, noticeGeneration);
            else for (const auto& person : people) terminar_sesion(person.generation);
            return 0;  // la ventana se cierra cuando cambia el estado
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

void update(std::vector<EstadoSesion> next) {
    const bool changed = next.size() != people.size();
    people = std::move(next);
    const auto s = people.empty() ? EstadoSesion{} : people.front();
    const int modo = s.rol == Rol::Preguntado ? 1 : (s.rol == Rol::Compartiendo || s.rol == Rol::Preparando) ? 2 : 0;
    if (!changed && noticeGeneration == s.generation && modo == modoAviso && (modo == 0 || g_aviso != nullptr)) {
        if (g_aviso) InvalidateRect(g_aviso, nullptr, FALSE);
        return;
    }
    if (g_aviso != nullptr) {
        DestroyWindow(g_aviso);
        g_aviso = nullptr;
    }
    actions.clear();
    grantFiles = false;
    noticeGeneration = s.generation;
    modoAviso = modo;
    hoverAviso = 0;
    avisoChico = false;
    if (modo == 0) return;
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    const REAL u = std::min(escalaDe(g_principal), (area.right - area.left) / (modoAviso == 1 ? 500.f : 680.f));
    const int w = std::min<int>(area.right - area.left, static_cast<int>((modo == 1 ? 500.f : 790.f) * u));
    const REAL promptHeight = (s.permisos & KR_PERM_FILES ? 298.f : 262.f) + (desktopConsent(s) ? 22.f : 0.f);
    const REAL rows = people.size() > 1 ? 56.f + 44.f * static_cast<REAL>(people.size()) : 66.f;
    const int h = std::min<int>(area.bottom - area.top - 16, static_cast<int>((modo == 1 ? promptHeight : rows) * u));
    const int x = area.left + (area.right - area.left - w) / 2;
    const int y = modo == 1 ? area.top + (area.bottom - area.top - h) / 2 : area.top + static_cast<int>(10 * u);
    g_aviso = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kClaseAviso, L"Kairos Remote", WS_POPUP, x, y, w, h,
                              nullptr, nullptr, GetModuleHandleW(nullptr), this);
    if (g_aviso == nullptr) {
        if (modo == 1) responder_solicitud(0, noticeGeneration);
        return;
    }
    if (modo == 1) {
        ShowWindow(g_aviso, SW_SHOW);
        SetForegroundWindow(g_aviso);
        MessageBeep(MB_ICONASTERISK);
        FLASHWINFO fw = {sizeof fw, g_principal, FLASHW_TRAY | FLASHW_TIMERNOFG, 0, 0};
        FlashWindowEx(&fw);
    } else {
        ShowWindow(g_aviso, SW_SHOWNOACTIVATE);
        UpdateWindow(g_aviso);
        SetTimer(g_aviso, kTimerOcultarAviso, 5000, nullptr);  // se achica solo a los 5 s
    }
}

};
Notice localBar, requestNotice;
