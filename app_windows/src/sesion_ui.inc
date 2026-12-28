// Ventanas de la sesión remota (diseño "Nébula"). Se incluye en principal.cpp después de home.inc.
//
// Aviso: ventana flotante, siempre visible, del equipo asistido. En modo "solicitud" pregunta si
// acepta (nada se comparte antes); en modo "compartiendo" es el indicador permanente con el botón
// Finalizar (requisito: el receptor ve la sesión y la puede terminar en cualquier momento).
// Visor: ventana maximizada del técnico con la pantalla remota escalada y el botón Finalizar.

const wchar_t kClaseAviso[] = L"KairosRemote.Aviso";
const wchar_t kClaseVisor[] = L"KairosRemote.Visor";
HWND g_aviso = nullptr, g_visor = nullptr;
int modoAviso = 0;          // 0 ninguno, 1 solicitud, 2 compartiendo
int hoverAviso = 0;         // 1 aceptar o finalizar, 2 rechazar
bool hoverVisor = false;
RectF avisoSi, avisoNo, avisoVer, visorFin;
uint32_t noticeGeneration = 0, viewerGeneration = 0;
RECT imageRect{};
Pressed sent;
bool moving = false;
kr_msg_input nextMove{};
bool previousMove = false;
DWORD lastMove = 0;
uint32_t ultimoAviso = 0;

REAL escalaDe(HWND hwnd) {
    HDC dc = GetDC(hwnd);
    const int dpi = dc ? GetDeviceCaps(dc, LOGPIXELSX) : 96;
    if (dc) ReleaseDC(hwnd, dc);
    return std::max(1.f, dpi / 96.f);
}

// Doble búfer común: dibuja en memoria con la función dada y copia de una vez.
template <typename F>
void pintarCon(HWND hwnd, HDC destino, F dibujo) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    const int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;
    HDC memoria = CreateCompatibleDC(destino);
    HBITMAP bmp = CreateCompatibleBitmap(destino, w, h);
    HGDIOBJ anterior = SelectObject(memoria, bmp);
    dibujo(memoria, static_cast<REAL>(w), static_cast<REAL>(h));
    BitBlt(destino, 0, 0, w, h, memoria, 0, 0, SRCCOPY);
    SelectObject(memoria, anterior);
    DeleteObject(bmp);
    DeleteDC(memoria);
}

// ---- Aviso ---------------------------------------------------------------------------------

void dibujarAviso(HDC hdc, REAL W, REAL H) {
    const EstadoSesion s = leer_sesion();
    const REAL u = escalaDe(g_aviso);
    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    SolidBrush fondo(rgb(0x050d1c));
    g.FillRectangle(&fondo, 0.f, 0.f, W, H);
    const uint32_t tinte = modoAviso == 2 ? kRojo : accent();
    tarjetaVidrio(g, RectF(0.5f, 0.5f, W - 1.f, H - 1.f), 12.f * u, tinte, true);
    const wchar_t* f = L"Segoe UI";
    const REAL m = 18.f * u;
    avisoSi = avisoNo = avisoVer = RectF();
    if (modoAviso == 1) {
        const REAL ic = 42.f * u;
        cajaIcono(g, RectF(m, m, ic, ic), IcoDar, accent());
        const REAL tx = m + ic + 14.f * u;
        texto(g, L"Solicitud de asistencia", f, FontStyleBold, 18.f * u, kTexto, RectF(tx, m - 2.f * u, W - tx - m, 26.f * u),
              StringAlignmentNear);
        texto(g, L"Nadie ve tu pantalla hasta que aceptes.", f, FontStyleRegular, 12.5f * u, kTenue,
              RectF(tx, m + 24.f * u, W - tx - m, 20.f * u), StringAlignmentNear);
        const REAL y = m + ic + 16.f * u;
        texto(g, s.quien.empty() ? L"Un técnico" : s.quien, f, FontStyleBold, 16.f * u, kAcento,
              RectF(m, y, W - m * 2, 26.f * u), StringAlignmentNear);
        texto(g, (s.permisos & KR_PERM_CONTROL) ? L"quiere ver tu pantalla y controlar el equipo." : L"quiere ver tu pantalla.", f, FontStyleRegular, 13.5f * u, kTexto,
              RectF(m, y + 26.f * u, W - m * 2, 22.f * u), StringAlignmentNear);
        texto(g, (s.permisos & KR_PERM_CLIPBOARD) ? L"Al aceptar también compartís el texto del portapapeles." : L"Podés finalizar en cualquier momento.", f, FontStyleRegular, 12.f * u, kTenue,
              RectF(m, y + 50.f * u, W - m * 2, 20.f * u), StringAlignmentNear);
        const REAL hb = 42.f * u, bw = (W - m * 2 - 24.f * u) / 3, yb = H - m - hb;
        avisoNo = RectF(m, yb, bw, hb);
        avisoVer = RectF(m + bw + 12.f * u, yb, bw, hb);
        avisoSi = RectF(W - m - bw, yb, bw, hb);
        botonMarca(g, avisoVer, L"Solo ver", IcoEquipo, false, hoverAviso == 3, 14.f * u);
        botonMarca(g, avisoNo, L"Rechazar", IcoCruz, false, hoverAviso == 2, 14.f * u);
        botonMarca(g, avisoSi, L"Aceptar", IcoCheck, true, hoverAviso == 1, 14.f * u);
    } else if (modoAviso == 2) {
        const REAL d = 10.f * u, cy = H / 2;
        SolidBrush halo(rgb(kRojo, 60));
        g.FillEllipse(&halo, m - d * .5f, cy - d, d * 2, d * 2);
        SolidBrush punto(rgb(kRojo));
        g.FillEllipse(&punto, m, cy - d / 2, d, d);
        const REAL bw = 118.f * u, hb = H - 22.f * u;
        avisoSi = RectF(W - m - bw, (H - hb) / 2, bw, hb);
        const REAL tx = m + d + 12.f * u;
        texto(g, (s.permisos & KR_PERM_CONTROL) ? L"Controlando este equipo" : L"Compartiendo tu pantalla con", f, FontStyleRegular, 11.5f * u, kTenue,
              RectF(tx, cy - 19.f * u, avisoSi.X - tx - 8.f * u, 18.f * u), StringAlignmentNear);
        texto(g, s.quien.empty() ? L"el técnico" : s.quien, f, FontStyleBold, 14.f * u, kTexto,
              RectF(tx, cy - 1.f * u, avisoSi.X - tx - 8.f * u, 22.f * u), StringAlignmentNear);
        botonMarca(g, avisoSi, L"Finalizar", IcoCruz, false, hoverAviso == 1, 13.f * u);
    }
}

LRESULT CALLBACK procAviso(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            pintarCon(hwnd, hdc, dibujarAviso);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_NCHITTEST: {
            // Se puede arrastrar desde cualquier parte que no sea un botón.
            POINT p = {static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
            ScreenToClient(hwnd, &p);
            const REAL x = static_cast<REAL>(p.x), y = static_cast<REAL>(p.y);
            return avisoSi.Contains(x, y) || avisoNo.Contains(x, y) || avisoVer.Contains(x, y) ? HTCLIENT : HTCAPTION;
        }
        case WM_MOUSEMOVE: {
            const REAL x = static_cast<REAL>(static_cast<short>(LOWORD(lp)));
            const REAL y = static_cast<REAL>(static_cast<short>(HIWORD(lp)));
            const int nuevo = avisoSi.Contains(x, y) ? 1 : avisoNo.Contains(x, y) ? 2 : avisoVer.Contains(x, y) ? 3 : 0;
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
            if (modoAviso == 1 && avisoSi.Contains(x, y)) responder_solicitud(kSessionPermissions, noticeGeneration);
            else if (modoAviso == 1 && avisoVer.Contains(x, y)) responder_solicitud(KR_PERM_VIEW, noticeGeneration);
            else if (modoAviso == 1 && avisoNo.Contains(x, y)) responder_solicitud(0, noticeGeneration);
            else if (modoAviso == 2 && avisoSi.Contains(x, y)) terminar_sesion();
            return 0;
        }
        case WM_KEYDOWN:
            if (wp == VK_ESCAPE && modoAviso == 1) responder_solicitud(0, noticeGeneration);  // Esc nunca acepta
            return 0;
        case WM_CLOSE:
            if (modoAviso == 1) responder_solicitud(0, noticeGeneration);
            else terminar_sesion();
            return 0;  // la ventana se cierra cuando cambia el estado
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

void actualizarAviso(const EstadoSesion& s) {
    const int modo = s.rol == Rol::Preguntado ? 1 : (s.rol == Rol::Compartiendo || s.rol == Rol::Preparando) ? 2 : 0;
    if (noticeGeneration == s.generation && modo == modoAviso && (modo == 0 || g_aviso != nullptr)) {
        if (g_aviso) InvalidateRect(g_aviso, nullptr, FALSE);
        return;
    }
    if (g_aviso != nullptr) {
        DestroyWindow(g_aviso);
        g_aviso = nullptr;
    }
    noticeGeneration = s.generation;
    modoAviso = modo;
    hoverAviso = 0;
    if (modo == 0) return;
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    const REAL u = escalaDe(g_principal);
    const int w = static_cast<int>((modo == 1 ? 500.f : 540.f) * u);
    const int h = static_cast<int>((modo == 1 ? 262.f : 66.f) * u);
    const int x = area.left + (area.right - area.left - w) / 2;
    const int y = modo == 1 ? area.top + (area.bottom - area.top - h) / 2 : area.top + static_cast<int>(10 * u);
    g_aviso = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, kClaseAviso, L"Kairos Remote", WS_POPUP, x, y, w, h,
                              nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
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
    }
}

// ---- Visor ---------------------------------------------------------------------------------

void dibujarVisor(HDC hdc, REAL W, REAL H) {
    const EstadoSesion s = leer_sesion();
    const REAL u = escalaDe(g_visor);
    const REAL barra = 52.f * u;
    RECT todo = {0, 0, static_cast<LONG>(W), static_cast<LONG>(H)};
    HBRUSH negro = CreateSolidBrush(RGB(2, 6, 14));
    FillRect(hdc, &todo, negro);
    DeleteObject(negro);
    imageRect = {};
    bool hayImagen = false;
    con_fotograma([&](const std::vector<uint8_t>& bgra, uint32_t fw, uint32_t fh) {
        if (fw == 0 || fh == 0 || bgra.size() < static_cast<size_t>(fw) * fh * 4) return;
        if (H <= barra) return;
        hayImagen = true;
        // Escalada sin deformar, centrada debajo de la barra.
        const REAL disponibleH = H - barra;
        const REAL esc = std::min(W / fw, disponibleH / fh);
        const int dw = static_cast<int>(fw * esc), dh = static_cast<int>(fh * esc);
        const int dx = static_cast<int>((W - dw) / 2), dy = static_cast<int>(barra + (disponibleH - dh) / 2);
        imageRect = {dx, dy, dx + dw, dy + dh};
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = static_cast<LONG>(fw);
        bi.bmiHeader.biHeight = -static_cast<LONG>(fh);  // de arriba abajo
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        SetStretchBltMode(hdc, esc < 1.f ? HALFTONE : COLORONCOLOR);
        SetBrushOrgEx(hdc, 0, 0, nullptr);
        StretchDIBits(hdc, dx, dy, dw, dh, 0, 0, static_cast<int>(fw), static_cast<int>(fh), bgra.data(), &bi,
                      DIB_RGB_COLORS, SRCCOPY);
    });

    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    LinearGradientBrush fb(RectF(0, 0, W, barra), rgb(0x0b1a33), rgb(kBarra), LinearGradientModeVertical);
    g.FillRectangle(&fb, 0.f, 0.f, W, barra);
    Pen linea(rgb(kLinea), 1.f);
    g.DrawLine(&linea, 0.f, barra - .5f, W, barra - .5f);
    const REAL m = 16.f * u;
    const REAL ic = 30.f * u;
    cajaIcono(g, RectF(m, (barra - ic) / 2, ic, ic), IcoEquipo, accent());
    const REAL bw = 124.f * u, hb = barra - 16.f * u;
    visorFin = RectF(W - m - bw, (barra - hb) / 2, bw, hb);
    const REAL tx = m + ic + 12.f * u;
    texto(g, L"Viendo la pantalla de " + formatear_codigo(s.otro), L"Segoe UI", FontStyleBold, 15.f * u, kTexto,
          RectF(tx, 0, std::max(10.f, visorFin.X - tx - 150.f * u), barra), StringAlignmentNear);
    const RectF chip(visorFin.X - 132.f * u, (barra - 26.f * u) / 2, 118.f * u, 26.f * u);
    GraphicsPath path;
    redondeado(path, chip.X, chip.Y, chip.Width, chip.Height, chip.Height / 2);
    SolidBrush fc(rgb(0x082a26));
    Pen bc(rgb(0x1a6b56), 1.f);
    g.FillPath(&fc, &path);
    g.DrawPath(&bc, &path);
    texto(g, (s.permisos & KR_PERM_CONTROL) ? L"Control" : L"Solo ver", L"Segoe UI", FontStyleBold, 12.f * u, 0x5cffc8, chip, StringAlignmentCenter);
    botonMarca(g, visorFin, L"Finalizar", IcoCruz, false, hoverVisor, 13.5f * u);
    if (!hayImagen) {
        texto(g, L"Esperando la imagen del otro equipo…", L"Segoe UI", FontStyleRegular, 16.f * u, kTenue,
              RectF(0, barra, W, H - barra), StringAlignmentCenter);
    }
}

void releaseViewer(HWND hwnd) {
    moving = previousMove = false;
    KillTimer(hwnd, 1);
    sent.release([](kr_msg_input m) { send_input(m, viewerGeneration); });
    if (GetCapture() == hwnd) ReleaseCapture();
}

void flushMove(HWND hwnd) {
    KillTimer(hwnd, 1);
    if (!moving) return;
    const DWORD elapsed = GetTickCount() - lastMove;
    if (previousMove && elapsed < 17) {
        SetTimer(hwnd, 1, 17 - elapsed, nullptr);
        return;
    }
    moving = false;
    if (previousMove && nextMove.x == sent.x && nextMove.y == sent.y) return;
    if (send_input(nextMove, viewerGeneration)) {
        sent.record(nextMove);
        lastMove = GetTickCount();
        previousMove = true;
    }
}

void viewerMouse(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    POINT p{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
    if (msg == WM_MOUSEWHEEL) ScreenToClient(hwnd, &p);
    kr_msg_input m{};
    if (!normalize_point(imageRect, p, sent.dragging(), m)) return;
    if (msg == WM_MOUSEMOVE) {
        m.kind = KR_INPUT_MOUSE_MOVE;
        nextMove = m;
        if (!moving) { moving = true; flushMove(hwnd); }
        return;
    }
    moving = false;
    KillTimer(hwnd, 1);
    if (msg == WM_MOUSEWHEEL) {
        m.kind = KR_INPUT_WHEEL;
        m.wheel = std::clamp<int>(GET_WHEEL_DELTA_WPARAM(wp), -1200, 1200);
    } else {
        const bool down = msg == WM_LBUTTONDOWN || msg == WM_RBUTTONDOWN || msg == WM_MBUTTONDOWN;
        m.kind = down ? KR_INPUT_MOUSE_DOWN : KR_INPUT_MOUSE_UP;
        m.button = msg == WM_LBUTTONDOWN || msg == WM_LBUTTONUP ? 1 :
                   msg == WM_RBUTTONDOWN || msg == WM_RBUTTONUP ? 2 : 3;
        if (!down && !sent.buttons[m.button]) return;
    }
    if (!send_input(m, viewerGeneration)) return;
    sent.record(m);
    if (sent.dragging()) SetCapture(hwnd);
    else if (GetCapture() == hwnd) ReleaseCapture();
}

LRESULT CALLBACK procVisor(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_TIMER:
            flushMove(hwnd);
            return 0;
        case WM_KILLFOCUS:
        case WM_CANCELMODE:
        case WM_DESTROY:
            releaseViewer(hwnd);
            return 0;
        case WM_CAPTURECHANGED:
            if (sent.dragging()) releaseViewer(hwnd);
            return 0;
        case WM_KEYDOWN: case WM_SYSKEYDOWN:
        case WM_KEYUP: case WM_SYSKEYUP: {
            if (wp < 1 || wp > 254 || GetFocus() != hwnd) break;
            kr_msg_input m{};
            m.kind = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN ? KR_INPUT_KEY_DOWN : KR_INPUT_KEY_UP;
            m.key = static_cast<uint32_t>(wp);
            if (lp & (1L << 24)) {
                if (wp == VK_CONTROL) m.key = VK_RCONTROL;
                if (wp == VK_MENU) m.key = VK_RMENU;
            }
            if (m.kind == KR_INPUT_KEY_UP && !sent.keys[m.key]) break;
            if (send_input(m, viewerGeneration)) {
                sent.record(m);
                return 0;
            }
            break;
        }
        case WM_SIZE:
            if (wp == SIZE_MINIMIZED) releaseViewer(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            pintarCon(hwnd, hdc, dibujarVisor);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            viewerMouse(hwnd, msg, wp, lp);
            const bool nuevo = visorFin.Contains(static_cast<REAL>(static_cast<short>(LOWORD(lp))),
                                                 static_cast<REAL>(static_cast<short>(HIWORD(lp))));
            if (nuevo != hoverVisor) {
                hoverVisor = nuevo;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&t);
            return 0;
        }
        case WM_MOUSELEAVE:
            hoverVisor = false;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT && hoverVisor) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN:
        case WM_RBUTTONUP: case WM_MBUTTONUP: case WM_MOUSEWHEEL:
            viewerMouse(hwnd, msg, wp, lp);
            return 0;
        case WM_LBUTTONUP:
            if (!sent.buttons[1] && visorFin.Contains(static_cast<REAL>(static_cast<short>(LOWORD(lp))),
                                  static_cast<REAL>(static_cast<short>(HIWORD(lp))))) {
                terminar_sesion();
            } else viewerMouse(hwnd, msg, wp, lp);
            return 0;
        case WM_CLOSE:
            terminar_sesion();
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

void actualizarVisor(const EstadoSesion& s) {
    if (g_visor && viewerGeneration != s.generation) {
        DestroyWindow(g_visor);
        g_visor = nullptr;
        hoverVisor = false;
    }
    if (s.rol == Rol::Viendo && g_visor == nullptr) {
        viewerGeneration = s.generation;
        imageRect = {};
        wchar_t titulo[96];
        swprintf(titulo, 96, L"Kairos Remote · %ls", formatear_codigo(s.otro).c_str());
        g_visor = CreateWindowExW(0, kClaseVisor, titulo, WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1100, 720,
                                  nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!g_visor) { terminar_sesion(); return; }
        ShowWindow(g_visor, SW_SHOWMAXIMIZED);  // requisito: toda la pantalla
        SetForegroundWindow(g_visor);
    } else if (s.rol != Rol::Viendo && g_visor != nullptr) {
        DestroyWindow(g_visor);
        g_visor = nullptr;
        hoverVisor = false;
    }
}

// Lo llama la ventana principal al recibir WM_APP_SESION.
void alCambiarSesion(HWND principal, WPARAM fotograma) {
    if (fotograma == 2) {
        receiveClipboard(principal);
        return;
    }
    if (fotograma) {
        if (g_visor) InvalidateRect(g_visor, nullptr, FALSE);
        return;
    }
    const EstadoSesion s = leer_sesion();
    if (s.avisos != ultimoAviso) {
        ultimoAviso = s.avisos;
        feedback = s.aviso;
    } else if (s.rol == Rol::Viendo) {
        feedback = L"Sesión en curso con " + formatear_codigo(s.otro) + L".";
    }
    actualizarAviso(s);
    if (s.rol == Rol::Preparando) {
        if (g_aviso && IsWindowVisible(g_aviso)) start_sharing(s.generation);
        else terminar_sesion();
    }
    watchClipboard(principal, s);
    actualizarVisor(s);
    InvalidateRect(principal, nullptr, FALSE);
}

void registrarVentanasSesion(HINSTANCE instancia) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof wc;
    wc.hInstance = instancia;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(instancia, MAKEINTRESOURCEW(1));
    wc.lpfnWndProc = procAviso;
    wc.lpszClassName = kClaseAviso;
    wc.style = CS_DROPSHADOW;
    RegisterClassExW(&wc);
    wc.style = 0;
    wc.lpfnWndProc = procVisor;
    wc.lpszClassName = kClaseVisor;
    RegisterClassExW(&wc);
}
