// Ventanas de la sesión remota (diseño "Nébula"). Se incluye en principal.cpp después de home.inc.
//
// Aviso: ventana flotante, siempre visible, del equipo asistido. En modo "solicitud" pregunta si
// acepta (nada se comparte antes); en modo "compartiendo" es el indicador permanente con el botón
// Finalizar (requisito: el receptor ve la sesión y la puede terminar en cualquier momento).
// Visor: ventana maximizada del técnico con la pantalla remota escalada y el botón Finalizar.

#include "reescalar.h"

const wchar_t kClaseAviso[] = L"KairosRemote.Aviso";
const wchar_t kClaseVisor[] = L"KairosRemote.Visor";
HWND g_aviso = nullptr, g_visor = nullptr;
int modoAviso = 0;          // 0 ninguno, 1 solicitud, 2 compartiendo
int hoverAviso = 0;         // 1 aceptar o finalizar, 2 rechazar
constexpr uint32_t kFinish = 1;
constexpr uint32_t kScreens = 5, kPrivacy = 6, kSystem = 7, kDesktopMenu = 8;
constexpr UINT_PTR kPrivacyTimer = 53;
RectF screenButton, privacyButton, systemButton, desktopButton;
uint32_t hoverVisor = 0;
bool androidControl = false;
AndroidText androidText;
struct NavigationButton {
    uint32_t key;
    const wchar_t* label;
    Ico icon;
    RectF bounds;
};
NavigationButton navigation[] = {
    {VK_BROWSER_BACK, L"Atrás", IcoBack, {}},
    {VK_BROWSER_HOME, L"Inicio", IcoInicio, {}},
    {VK_APPS, L"Recientes", IcoRecientes, {}}
};
RectF avisoSi, avisoNo, avisoVer, visorFin;
// Entrada 045: el aviso del equipo asistido se achica a una pastilla (botón Ocultar o a los 5 s) y el
// visor puede pasar a pantalla completa (botón o F11), sin barra: 1:1 si las pantallas coinciden.
RectF avisoOcultar, visorPantalla;
bool avisoChico = false;
constexpr UINT_PTR kTimerOcultarAviso = 51, kTimerBarra = 52;
constexpr uint32_t kFullscreen = 2;
bool pantallaCompleta = false, mostrarBarra = true;
LONG_PTR estiloVisor = 0;
WINDOWPLACEMENT colocacionVisor{sizeof(WINDOWPLACEMENT)};
REAL barraPx = 0;
uint32_t noticeGeneration = 0, viewerGeneration = 0;
RECT imageRect{};
ViewerFrame visible;
Pressed sent;

// ---- Entrada 041: puntero aparte y dibujo rápido -------------------------------------------
constexpr UINT_PTR kTimerNitidez = 7;   // redibuja con suavizado cuando la imagen se queda quieta
constexpr DWORD kQuietoMs = 250;
uint64_t ultimoMostrado = 0;            // secuencia del último cuadro dibujado
bool hayMostrado = false;
DWORD ultimoCuadroTick = 0;
kr_msg_cursor cursorRemoto{};
bool hayCursorRemoto = false;
DWORD ultimoMovimientoLocal = 0;        // el técnico movió su mouse sobre la imagen

// Imagen ya escalada: redibujar por el puntero o la barra no vuelve a escalar el cuadro.
struct Escalada {
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ previo = nullptr;
    void* bits = nullptr;  // entrada 048: sección DIB, se escribe directo con el escalador propio
    int w = 0, h = 0;
    uint64_t sequence = 0;
    bool suave = false, valida = false;
    void liberar() {
        if (dc) { SelectObject(dc, previo); DeleteDC(dc); }
        if (bmp) DeleteObject(bmp);
        *this = Escalada{};
    }
} escalada;
reescalar::Escalador escalador;

// Entrada 048: lo que llega de verdad, a la vista en la barra (resolución, tasa y cuadros por segundo).
struct Medicion {
    DWORD desde = 0;
    uint32_t cuadros = 0;
    uint64_t bytes = 0;
    uint32_t fps = 0, kbps = 0, ancho = 0, alto = 0;
    bool lista = false;
} medicion;

// Búfer persistente del visor: un cuadro nuevo solo vuelve a dibujar la imagen, no la barra.
struct BuferVisor {
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ previo = nullptr;
    int w = 0, h = 0;
    void liberar() {
        if (dc) { SelectObject(dc, previo); DeleteDC(dc); }
        if (bmp) DeleteObject(bmp);
        *this = BuferVisor{};
    }
} buferVisor;

LPCWSTR cursor_id(uint32_t shape) {
    static const LPCWSTR ids[] = {IDC_ARROW, IDC_IBEAM, IDC_HAND, IDC_WAIT, IDC_APPSTARTING, IDC_CROSS,
                                  IDC_SIZENS, IDC_SIZEWE, IDC_SIZENWSE, IDC_SIZENESW, IDC_SIZEALL, IDC_NO,
                                  IDC_HELP, IDC_UPARROW};
    return shape < sizeof ids / sizeof ids[0] ? ids[shape] : IDC_ARROW;
}

// Con control, el puntero local del técnico (con la forma del remoto) es el que se ve sobre la
// imagen: responde en el acto. El remoto se dibuja cuando el técnico no lo está moviendo.
bool punteroLocalManda(const EstadoSesion& s) {
    return (s.permisos & KR_PERM_CONTROL) && GetTickCount() - ultimoMovimientoLocal < 1500;
}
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

template <typename F>
void pintarVisor(HWND hwnd, HDC destino, const RECT& zona, F dibujo) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    const int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;
    RECT parte = rc;
    if (!buferVisor.dc || buferVisor.w != w || buferVisor.h != h) {
        buferVisor.liberar();
        buferVisor.dc = CreateCompatibleDC(destino);
        buferVisor.bmp = buferVisor.dc ? CreateCompatibleBitmap(destino, w, h) : nullptr;
        if (!buferVisor.bmp) { buferVisor.liberar(); pintarCon(hwnd, destino, dibujo); return; }
        buferVisor.previo = SelectObject(buferVisor.dc, buferVisor.bmp);
        buferVisor.w = w;
        buferVisor.h = h;
    } else {
        IntersectRect(&parte, &zona, &rc);
    }
    if (IsRectEmpty(&parte)) return;
    const int guardado = SaveDC(buferVisor.dc);
    IntersectClipRect(buferVisor.dc, parte.left, parte.top, parte.right, parte.bottom);
    dibujo(buferVisor.dc, static_cast<REAL>(w), static_cast<REAL>(h));
    RestoreDC(buferVisor.dc, guardado);
    BitBlt(destino, parte.left, parte.top, parte.right - parte.left, parte.bottom - parte.top, buferVisor.dc,
           parte.left, parte.top, SRCCOPY);
}

// Un cuadro o el puntero nuevo: solo la imagen (la barra queda como estaba).
void invalidarImagen(HWND hwnd) {
    if (IsRectEmpty(&imageRect) || (pantallaCompleta && mostrarBarra)) InvalidateRect(hwnd, nullptr, FALSE);
    else InvalidateRect(hwnd, &imageRect, FALSE);
}

// ---- Aviso ---------------------------------------------------------------------------------

#include "session_tools.inc"

const wchar_t* desktopConsent(const EstadoSesion& s) {
    if (!(s.permisos & KR_PERM_CONTROL)) return nullptr;
    const bool privacy = (s.features & KR_FEATURE_PRIVACY) && groups[Privacy].fields[privacyModeField].value;
    if (s.features & KR_FEATURE_SYSTEM)
        return privacy ? L"Podrá ocultar la pantalla, bloquear el equipo y cerrar sesión en Windows."
                       : L"Podrá bloquear el equipo y cerrar sesión en Windows.";
    return privacy ? L"Podrá ocultar la pantalla y bloquear el teclado y el mouse locales." : nullptr;
}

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
    avisoSi = avisoNo = avisoVer = avisoOcultar = RectF();
    shareFiles = shareChat = allowFiles = RectF();
    if (modoAviso == 2 && avisoChico) {
        // Pastilla: sigue indicando que hay una sesión; un clic la vuelve a abrir.
        const REAL d = 9.f * u, cy = H / 2;
        SolidBrush punto(rgb(kRojo));
        g.FillEllipse(&punto, 12.f * u, cy - d / 2, d, d);
        texto(g, (s.permisos & KR_PERM_CONTROL) ? L"Controlado · Mostrar" : L"Compartiendo · Mostrar", f,
              FontStyleBold, 12.f * u, kTexto, RectF(12.f * u + d + 8.f * u, 0, W - 30.f * u - d, H),
              StringAlignmentNear);
        avisoOcultar = RectF(0, 0, W, H);  // toda la pastilla
        return;
    }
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
        const auto consent = desktopConsent(s);
        if (consent) texto(g, consent, f, FontStyleRegular, 12.f * u, kTexto,
                           RectF(m, y + 72.f * u, W - m * 2, 20.f * u), StringAlignmentNear);
        if (s.permisos & KR_PERM_FILES) {
            allowFiles = RectF(m, y + (consent ? 96.f : 74.f) * u, W - m * 2, 32.f * u);
            botonMarca(g, allowFiles, grantFiles ? L"Transferir archivos · Sí" : L"Transferir archivos · No",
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
    const REAL u = escalaDe(g_principal);
    const int w = std::min<int>(area.right - area.left, static_cast<int>((chico ? 200.f : 790.f) * u)), h = static_cast<int>((chico ? 30.f : 66.f) * u);
    SetWindowPos(hwnd, HWND_TOPMOST, area.left + (area.right - area.left - w) / 2, area.top + static_cast<int>(6 * u), w,
                 h, SWP_NOACTIVATE);
    hoverAviso = 0;
    InvalidateRect(hwnd, nullptr, FALSE);
}

LRESULT CALLBACK procAviso(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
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
                if (modoAviso == 2 && !avisoChico) {
                    if (PtInRect(&rc, c)) SetTimer(hwnd, kTimerOcultarAviso, 2000, nullptr);  // lo están usando
                    else tamanoAviso(hwnd, true);
                }
            }
            return 0;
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
            if (modoAviso == 1 && allowFiles.Contains(x, y)) {
                grantFiles = !grantFiles;
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (modoAviso == 2 && shareChat.Contains(x, y)) showChat(false);
            else if (modoAviso == 2 && shareFiles.Contains(x, y)) selectFiles(hwnd, noticeGeneration);
            else if (modoAviso == 1 && avisoSi.Contains(x, y))
                responder_solicitud(grantFiles ? kSessionPermissions :
                                     kSessionPermissions & ~static_cast<uint32_t>(KR_PERM_FILES), noticeGeneration);
            else if (modoAviso == 1 && avisoVer.Contains(x, y)) responder_solicitud(KR_PERM_VIEW, noticeGeneration);
            else if (modoAviso == 1 && avisoNo.Contains(x, y)) responder_solicitud(0, noticeGeneration);
            else if (modoAviso == 2 && avisoChico && avisoOcultar.Contains(x, y)) {
                tamanoAviso(hwnd, false);
                SetTimer(hwnd, kTimerOcultarAviso, 5000, nullptr);
            } else if (modoAviso == 2 && avisoOcultar.Contains(x, y)) tamanoAviso(hwnd, true);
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
    grantFiles = false;
    noticeGeneration = s.generation;
    modoAviso = modo;
    hoverAviso = 0;
    avisoChico = false;
    if (modo == 0) return;
    RECT area;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &area, 0);
    const REAL u = escalaDe(g_principal);
    const int w = std::min<int>(area.right - area.left, static_cast<int>((modo == 1 ? 500.f : 790.f) * u));
    const REAL promptHeight = (s.permisos & KR_PERM_FILES ? 298.f : 262.f) + (desktopConsent(s) ? 22.f : 0.f);
    const int h = static_cast<int>((modo == 1 ? promptHeight : 66.f) * u);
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
        SetTimer(g_aviso, kTimerOcultarAviso, 5000, nullptr);  // se achica solo a los 5 s
    }
}

// ---- Visor ---------------------------------------------------------------------------------

uint32_t viewerButton(LPARAM lp) {
    const REAL x = static_cast<REAL>(static_cast<short>(LOWORD(lp)));
    const REAL y = static_cast<REAL>(static_cast<short>(HIWORD(lp)));
    if (screenButton.Contains(x, y)) return kScreens;
    if (privacyButton.Contains(x, y)) return kPrivacy;
    if (systemButton.Contains(x, y)) return kSystem;
    if (desktopButton.Contains(x, y)) return kDesktopMenu;
    if (chatButton.Contains(x, y)) return kChat;
    if (filesButton.Contains(x, y)) return kFiles;
    if (visorFin.Contains(x, y)) return kFinish;
    if (visorPantalla.Contains(x, y)) return kFullscreen;
    if (androidControl) {
        for (const auto& button : navigation) if (button.bounds.Contains(x, y)) return button.key;
    }
    return 0;
}

void alternarPantallaCompleta(HWND hwnd) {
    if (!pantallaCompleta) {
        colocacionVisor.length = sizeof colocacionVisor;
        GetWindowPlacement(hwnd, &colocacionVisor);
        estiloVisor = GetWindowLongPtrW(hwnd, GWL_STYLE);
        MONITORINFO mi{sizeof mi};
        if (!GetMonitorInfoW(MonitorFromWindow(hwnd, MONITOR_DEFAULTTONEAREST), &mi)) return;
        SetWindowLongPtrW(hwnd, GWL_STYLE, (estiloVisor & ~WS_OVERLAPPEDWINDOW) | WS_POPUP);
        SetWindowPos(hwnd, HWND_TOP, mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right - mi.rcMonitor.left,
                     mi.rcMonitor.bottom - mi.rcMonitor.top, SWP_FRAMECHANGED | SWP_NOOWNERZORDER);
        pantallaCompleta = true;
        mostrarBarra = true;
        SetTimer(hwnd, kTimerBarra, 2500, nullptr);
    } else {
        SetWindowLongPtrW(hwnd, GWL_STYLE, estiloVisor);
        SetWindowPlacement(hwnd, &colocacionVisor);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                                                    SWP_NOOWNERZORDER);
        pantallaCompleta = false;
        mostrarBarra = true;
        KillTimer(hwnd, kTimerBarra);
    }
    InvalidateRect(hwnd, nullptr, FALSE);
}

void dibujarVisor(HDC hdc, REAL W, REAL H) {
    const EstadoSesion s = leer_sesion();
    const REAL u = escalaDe(g_visor);
    const REAL barra = 52.f * u;
    // En pantalla completa la imagen usa todo el monitor y la barra aparece encima al llevar el
    // mouse arriba de todo.
    const REAL reservada = pantallaCompleta ? 0.f : barra;
    barraPx = pantallaCompleta && !mostrarBarra ? 0.f : barra;
    RECT todo = {0, 0, static_cast<LONG>(W), static_cast<LONG>(H)};
    HBRUSH negro = CreateSolidBrush(RGB(2, 6, 14));
    FillRect(hdc, &todo, negro);
    DeleteObject(negro);
    imageRect = {};
    bool hayImagen = false;
    latest_frame(visible, viewerGeneration);
    const bool nuevo = !visible.pixels.empty() && (!hayMostrado || visible.sequence != ultimoMostrado);
    if (nuevo) {
        ultimoCuadroTick = GetTickCount();
        const DWORD ahora = ultimoCuadroTick;
        if (!medicion.desde) medicion.desde = ahora;
        ++medicion.cuadros;
        medicion.bytes += visible.bytes;
        medicion.ancho = visible.width;
        medicion.alto = visible.height;
        if (ahora - medicion.desde >= 1000) {
            const DWORD periodo = ahora - medicion.desde;
            medicion.fps = static_cast<uint32_t>((medicion.cuadros * 1000ull + periodo / 2) / periodo);
            medicion.kbps = static_cast<uint32_t>(medicion.bytes * 8 / periodo);
            medicion.cuadros = 0;
            medicion.bytes = 0;
            medicion.desde = ahora;
            medicion.lista = true;
            InvalidateRect(g_visor, nullptr, FALSE);  // la barra muestra la medición nueva (una vez por segundo)
        }
    }
    [&](const std::vector<uint8_t>& bgra, uint32_t fw, uint32_t fh) {
        if (fw == 0 || fh == 0 || bgra.size() < static_cast<size_t>(fw) * fh * 4) return;
        const REAL available = W - static_cast<REAL>(chatWidth(static_cast<int>(W)));
        if (available <= 0) return;
        imageRect = viewer_image_rect(available, H, reservada, fw, fh);
        const int dx = imageRect.left, dy = imageRect.top;
        const int dw = imageRect.right - dx, dh = imageRect.bottom - dy;
        if (dw <= 0 || dh <= 0) return;
        hayImagen = true;
        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof bi.bmiHeader;
        bi.bmiHeader.biWidth = static_cast<LONG>(fw);
        bi.bmiHeader.biHeight = -static_cast<LONG>(fh);  // de arriba abajo
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;
        // Entrada 044: siempre HALFTONE al achicar. El escalado rápido (COLORONCOLOR) dejaba el texto
        // serruchado y, con una animación en la pantalla remota, nunca se volvía a suavizar. El costo
        // queda acotado: se escala una vez por cuadro nuevo (caché «escalada»).
        const bool achica = available < fw || H - barra < fh;
        const bool suave = achica;
        if (!escalada.valida || escalada.w != dw || escalada.h != dh || escalada.sequence != visible.sequence ||
            escalada.suave != suave) {
            if (escalada.w != dw || escalada.h != dh || !escalada.dc) {
                escalada.liberar();
                BITMAPINFO di = bi;
                di.bmiHeader.biWidth = dw;
                di.bmiHeader.biHeight = -dh;
                escalada.dc = CreateCompatibleDC(hdc);
                escalada.bmp = escalada.dc ? CreateDIBSection(hdc, &di, DIB_RGB_COLORS, &escalada.bits, nullptr, 0)
                                           : nullptr;
                if (!escalada.bmp || !escalada.bits) { escalada.liberar(); }
                else { escalada.previo = SelectObject(escalada.dc, escalada.bmp); escalada.w = dw; escalada.h = dh; }
            }
            HDC destino = escalada.dc ? escalada.dc : hdc;
            const int ox = escalada.dc ? 0 : dx, oy = escalada.dc ? 0 : dy;
            // Entrada 048: achicar con el escalador propio (~4 ms) en lugar de HALFTONE (~29 ms por cuadro).
            bool hecho = false;
            if (suave && escalada.bits && dw <= static_cast<int>(fw) && dh <= static_cast<int>(fh)) {
                GdiFlush();
                hecho = escalador.achicar(bgra.data(), fw, fh, static_cast<size_t>(fw) * 4, static_cast<uint32_t>(dw),
                                          static_cast<uint32_t>(dh), static_cast<uint8_t*>(escalada.bits));
            }
            if (!hecho) {
                SetStretchBltMode(destino, suave ? HALFTONE : COLORONCOLOR);
                SetBrushOrgEx(destino, 0, 0, nullptr);
                StretchDIBits(destino, ox, oy, dw, dh, 0, 0, static_cast<int>(fw), static_cast<int>(fh), bgra.data(),
                              &bi, DIB_RGB_COLORS, SRCCOPY);
            }
            escalada.valida = escalada.dc != nullptr;
            escalada.sequence = visible.sequence;
            escalada.suave = suave;
        }
        if (escalada.valida) BitBlt(hdc, dx, dy, dw, dh, escalada.dc, 0, 0, SRCCOPY);
    }(visible.pixels, visible.width, visible.height);
    if (hayImagen && nuevo) {
        ultimoMostrado = visible.sequence;
        hayMostrado = true;
        video_shown(visible.sequence, viewerGeneration);
    }
    if (hayImagen && s.flujo && hayCursorRemoto && cursorRemoto.visible && !punteroLocalManda(s)) {
        HCURSOR c = LoadCursorW(nullptr, cursor_id(cursorRemoto.shape));
        ICONINFO info{};
        if (c && GetIconInfo(c, &info)) {
            const int dw = imageRect.right - imageRect.left, dh = imageRect.bottom - imageRect.top;
            const int x = imageRect.left + MulDiv(static_cast<int>(cursorRemoto.x), dw - 1, 65535);
            const int y = imageRect.top + MulDiv(static_cast<int>(cursorRemoto.y), dh - 1, 65535);
            DrawIconEx(hdc, x - static_cast<int>(info.xHotspot), y - static_cast<int>(info.yHotspot), c, 0, 0, 0,
                       nullptr, DI_NORMAL);
            if (info.hbmColor) DeleteObject(info.hbmColor);
            if (info.hbmMask) DeleteObject(info.hbmMask);
        }
    }

    // Entrada 048: un cuadro nuevo invalida solo la imagen; la barra (GDI+) se dibuja si toca la zona.
    RECT recorte{};
    if (hayImagen && GetClipBox(hdc, &recorte) != NULLREGION && recorte.top >= static_cast<LONG>(barraPx) &&
        !(pantallaCompleta && mostrarBarra))
        return;
    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    if (!hayImagen) {
        texto(g, L"Esperando la imagen del otro equipo…", L"Segoe UI", FontStyleRegular, 16.f * u, kTenue,
              RectF(0, reservada, W, H - reservada), StringAlignmentCenter);
    }
    chatButton = filesButton = RectF();
    screenButton = privacyButton = systemButton = desktopButton = RectF();
    if (pantallaCompleta && !mostrarBarra) {
        visorFin = visorPantalla = RectF();
        for (auto& button : navigation) button.bounds = RectF();
        return;
    }
    LinearGradientBrush fb(RectF(0, 0, W, barra), rgb(0x0b1a33), rgb(kBarra), LinearGradientModeVertical);
    g.FillRectangle(&fb, 0.f, 0.f, W, barra);
    Pen linea(rgb(kLinea), 1.f);
    g.DrawLine(&linea, 0.f, barra - .5f, W, barra - .5f);
    const REAL m = 16.f * u;
    const REAL ic = 30.f * u;
    const bool android = s.platform == KR_PLATFORM_ANDROID;
    const bool screens = desktop_allowed(s, KR_FRAME_MONITORS) && s.screens.count > 1;
    const bool privacy = desktop_allowed(s, KR_FRAME_PRIVACY);
    const bool systemActions = desktop_allowed(s, KR_FRAME_SYSTEM);
    const bool desktop = screens || privacy || systemActions;
    const bool collapse = desktop && W < 1020.f * u;
    const bool compact = (androidControl || chat_allowed(s) || files_allowed(s) || desktop) &&
                         W < (desktop ? 790.f : 620.f) * u;
    const bool iconsOnly = (androidControl || chat_allowed(s) || files_allowed(s) || desktop) &&
                           W < (desktop ? 590.f : 420.f) * u;
    const REAL bw = iconsOnly ? 36.f * u : 124.f * u, hb = barra - 16.f * u;
    visorFin = RectF(W - m - bw, (barra - hb) / 2, bw, hb);
    const REAL fsw = iconsOnly || compact ? 36.f * u : 170.f * u;
    visorPantalla = RectF(visorFin.X - fsw - 8.f * u, visorFin.Y, fsw, hb);
    REAL left = visorPantalla.X;
    if (chat_allowed(s)) {
        const REAL width = (iconsOnly ? 36.f : 84.f) * u;
        left -= width + 8.f * u;
        chatButton = RectF(left, visorFin.Y, width, hb);
        botonMarca(g, chatButton, iconsOnly ? L"" : L"Chat", IcoDar, false, hoverVisor == kChat, 13.f * u);
    }
    if (files_allowed(s)) {
        const REAL width = (iconsOnly ? 36.f : 114.f) * u;
        left -= width + 8.f * u;
        filesButton = RectF(left, visorFin.Y, width, hb);
        botonMarca(g, filesButton, iconsOnly ? L"" : L"Archivos", IcoCopiar, false, hoverVisor == kFiles, 13.f * u);
    }
    auto addButton = [&](RectF& box, REAL width, const std::wstring& label, Ico icon, uint32_t key, bool active) {
        left -= (width + 8.f) * u;
        box = RectF(left, visorFin.Y, width * u, hb);
        botonMarca(g, box, label.c_str(), icon, active, hoverVisor == key, 13.f * u);
    };
    if (collapse) {
        addButton(desktopButton, iconsOnly ? 36.f : 112.f, iconsOnly ? L"" : L"Opciones", IcoAjustes,
                  kDesktopMenu, s.privacy == KR_PRIVACY_ON);
    } else {
        if (systemActions) addButton(systemButton, 108.f, L"Sistema", IcoAjustes, kSystem, false);
        if (privacy) {
            if (s.privacy == KR_PRIVACY_DENIED || s.privacy == KR_PRIVACY_UNAVAILABLE) {
                left -= 185.f * u;
                texto(g, s.privacy == KR_PRIVACY_DENIED ? L"Privacidad no permitida" : L"Privacidad no disponible",
                      L"Segoe UI", FontStyleRegular, 12.f * u, kTenue, RectF(left, 0, 177.f * u, barra), StringAlignmentCenter);
            } else {
                addButton(privacyButton, 150.f, s.privacy == KR_PRIVACY_ON ? L"Privacidad · Sí" : L"Privacidad",
                          IcoCandado, kPrivacy, s.privacy == KR_PRIVACY_ON);
            }
        }
        if (screens) addButton(screenButton, 136.f, s.screens.selected ?
            L"Pantalla " + std::to_wstring(s.screens.selected) : L"Todas", IcoEquipo, kScreens, false);
    }
    if (androidControl) {
        const REAL gap = 8.f * u;
        const REAL width = compact ? std::clamp((left - m) / 3 - gap, 1.f, 40.f * u) : 106.f * u;
        left -= 3 * (width + gap);
        REAL x = left;
        for (auto& button : navigation) {
            button.bounds = RectF(x, visorFin.Y, width, hb);
            botonMarca(g, button.bounds, compact ? L"" : button.label, button.icon, false,
                       hoverVisor == button.key, 13.5f * u);
            x += width + gap;
        }
    }
    const REAL tx = m + ic + 12.f * u;
    const bool stats = medicion.lista && !android && left >= 492.f * u;
    const REAL titleWidth = left - tx - (stats ? 422.f : 150.f) * u;
    if (titleWidth >= 110.f * u) {
        cajaIcono(g, RectF(m, (barra - ic) / 2, ic, ic), IcoEquipo, accent());
        const std::wstring title = titleWidth < 300.f * u ? L"" : L"Viendo la pantalla de ";
        texto(g, title + formatear_codigo(s.otro), L"Segoe UI", FontStyleBold, 15.f * u, kTexto,
              RectF(tx, 0, std::max(10.f, titleWidth), barra), StringAlignmentNear);
    }
    // Entrada 048: lo que llega de verdad, para saber si es la red o el equipo.
    if (stats) {
        wchar_t dato[96];
        swprintf(dato, 96, L"%u×%u · %u,%u Mbps · %u FPS", medicion.ancho, medicion.alto, medicion.kbps / 1000,
                 medicion.kbps % 1000 / 100, medicion.fps);
        texto(g, dato, L"Segoe UI", FontStyleRegular, 12.f * u, kTenue,
              RectF(left - 132.f * u - 280.f * u, 0, 266.f * u, barra), StringAlignmentFar);
    }
    if (left >= 148.f * u) {
        const RectF chip(left - 132.f * u, (barra - 26.f * u) / 2, 118.f * u, 26.f * u);
        GraphicsPath path;
        redondeado(path, chip.X, chip.Y, chip.Width, chip.Height, chip.Height / 2);
        SolidBrush fc(rgb(0x082a26));
        Pen bc(rgb(0x1a6b56), 1.f);
        g.FillPath(&fc, &path);
        g.DrawPath(&bc, &path);
        const std::wstring mode = (s.permisos & KR_PERM_CONTROL) ? L"Control" : L"Solo ver";
        texto(g, android ? L"Android · " + mode : mode, L"Segoe UI", FontStyleBold,
              (android ? 11.f : 12.f) * u, 0x5cffc8, chip, StringAlignmentCenter);
    }
    botonMarca(g, visorPantalla, iconsOnly || compact ? L"" : pantallaCompleta ? L"Salir de pantalla completa" :
               L"Pantalla completa", IcoEquipo, false, hoverVisor == kFullscreen, 13.f * u);
    botonMarca(g, visorFin, iconsOnly ? L"" : L"Finalizar", IcoCruz, false, hoverVisor == kFinish, 13.5f * u);
}

void releaseViewer(HWND hwnd) {
    androidText = {};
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
    // Con la barra visible encima de la imagen (pantalla completa), los clics sobre ella no van al otro equipo.
    if (pantallaCompleta && mostrarBarra && msg != WM_MOUSEWHEEL &&
        static_cast<short>(HIWORD(lp)) < static_cast<int>(barraPx) && !sent.dragging()) return;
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
        if (down && GetFocus() != hwnd) SetFocus(hwnd);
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

void desktopMenu(HWND hwnd, uint32_t button) {
    const auto state = leer_sesion();
    const uint32_t generation = state.generation;
    if (generation != viewerGeneration || state.rol != Rol::Viendo) return;
    releaseViewer(hwnd);
    const bool all = button == kDesktopMenu;
    const uint32_t toggle = state.privacy == KR_PRIVACY_ON ? KR_PRIVACY_DISABLE : KR_PRIVACY_ENABLE;
    if (button == kPrivacy) {
        send_desktop(generation, toggle);
        return;
    }
    HMENU popup = CreatePopupMenu();
    if (!popup) return;
    if ((all || button == kScreens) && desktop_allowed(state, KR_FRAME_MONITORS) && state.screens.count > 1) {
        for (uint32_t i = 1; i <= state.screens.count; ++i) {
            std::wstring label = L"Pantalla " + std::to_wstring(i);
            if (i == 1) label += L" (principal)";
            AppendMenuW(popup, MF_STRING | (state.screens.selected == i ? MF_CHECKED : 0), 100 + i, label.c_str());
        }
        AppendMenuW(popup, MF_STRING | (state.screens.selected ? 0 : MF_CHECKED), 100, L"Todas");
    }
    if (all && desktop_allowed(state, KR_FRAME_PRIVACY)) {
        if (GetMenuItemCount(popup)) AppendMenuW(popup, MF_SEPARATOR, 0, nullptr);
        const bool denied = state.privacy == KR_PRIVACY_DENIED, unavailable = state.privacy == KR_PRIVACY_UNAVAILABLE;
        AppendMenuW(popup, MF_STRING | (denied || unavailable ? MF_GRAYED : 0) |
                    (state.privacy == KR_PRIVACY_ON ? MF_CHECKED : 0), toggle,
                    denied ? L"Privacidad no permitida" : unavailable ? L"Privacidad no disponible" : L"Privacidad");
    }
    if ((all || button == kSystem) && desktop_allowed(state, KR_FRAME_SYSTEM)) {
        if (GetMenuItemCount(popup)) AppendMenuW(popup, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(popup, MF_STRING, KR_SYSTEM_LOCK, L"Bloquear");
        AppendMenuW(popup, MF_STRING, KR_SYSTEM_LOGOFF, L"Cerrar sesión de Windows…");
    }
    POINT point{};
    GetCursorPos(&point);
    const UINT id = TrackPopupMenu(popup, TPM_RETURNCMD | TPM_NONOTIFY, point.x, point.y, 0, hwnd, nullptr);
    DestroyMenu(popup);
    if (!id || !IsWindow(hwnd)) return;
    if (id >= 100) {
        send_desktop(generation, KR_MONITOR_SELECT, id - 100, state.screens.revision);
        return;
    }
    if (id == KR_SYSTEM_LOGOFF && MessageBoxW(hwnd,
        L"Se cerrarán los programas abiertos del usuario y terminará la sesión remota. "
        L"Se pueden perder los cambios sin guardar.\n\n¿Cerrar la sesión de Windows del equipo asistido?",
        L"Kairos Remote", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) != IDYES) return;
    send_desktop(generation, id);
}

void desktopNotice(uint32_t op, uint32_t generation) {
    if (!g_visor || generation != viewerGeneration || leer_sesion().generation != generation) return;
    InvalidateRect(g_visor, nullptr, FALSE);
    if (op == KR_PRIVACY_ON) SetTimer(g_visor, kPrivacyTimer, 1000, nullptr);
    if (op == KR_PRIVACY_OFF || op == KR_PRIVACY_DENIED || op == KR_PRIVACY_UNAVAILABLE)
        KillTimer(g_visor, kPrivacyTimer);
    const wchar_t* message = nullptr;
    if (op == KR_PRIVACY_DENIED) message = L"El equipo asistido no permite el modo privacidad en Ajustes.";
    if (op == KR_PRIVACY_UNAVAILABLE) message = L"Privacidad no disponible. Se necesita Windows 10 versión 2004 o posterior y poder excluir la cubierta de la captura y bloquear la entrada local.";
    if (op == KR_SYSTEM_LOCKED) message = L"Se solicitó el bloqueo. Esta versión todavía no permite escribir la contraseña en la pantalla de bloqueo.";
    if (op == KR_SYSTEM_FAILED) message = L"Windows no pudo realizar la acción solicitada.";
    if (message) MessageBoxW(g_visor, message, L"Kairos Remote", MB_OK | MB_ICONINFORMATION);
}

LRESULT CALLBACK procVisor(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_TIMER:
            if (wp == kPrivacyTimer) {
                send_desktop(viewerGeneration, KR_PRIVACY_KEEPALIVE);
            } else if (wp == kTimerNitidez) {
                KillTimer(hwnd, kTimerNitidez);
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (wp == kTimerBarra) {
                POINT c;
                GetCursorPos(&c);
                ScreenToClient(hwnd, &c);
                if (pantallaCompleta && c.y > static_cast<LONG>(52.f * escalaDe(hwnd))) {
                    KillTimer(hwnd, kTimerBarra);
                    mostrarBarra = false;
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            } else flushMove(hwnd);
            return 0;
        case WM_KILLFOCUS:
        case WM_CANCELMODE:
        case WM_DESTROY:
            if (msg == WM_DESTROY) { visible = {}; escalada.liberar(); }
            releaseViewer(hwnd);
            return 0;
        case WM_CAPTURECHANGED:
            if (sent.dragging()) releaseViewer(hwnd);
            return 0;
        case WM_CHAR: case WM_SYSCHAR: {
            if (!androidControl || GetFocus() != hwnd) break;
            const bool shortcut = GetKeyState(VK_CONTROL) < 0 && GetKeyState(VK_RMENU) >= 0;
            kr_msg_input m{};
            if (androidText.append(wp, shortcut, m)) send_input(m, viewerGeneration);
            return 0;
        }
        case WM_KEYDOWN: case WM_SYSKEYDOWN:
        case WM_KEYUP: case WM_SYSKEYUP: {
            if (wp < 1 || wp > 254 || GetFocus() != hwnd) break;
            if (wp == VK_F11) {  // pantalla completa: no se envía al otro equipo
                if (msg == WM_KEYDOWN && !(lp & (1L << 30))) alternarPantallaCompleta(hwnd);
                return 0;
            }
            kr_msg_input m{};
            m.kind = msg == WM_KEYDOWN || msg == WM_SYSKEYDOWN ? KR_INPUT_KEY_DOWN : KR_INPUT_KEY_UP;
            m.key = static_cast<uint32_t>(wp);
            if (lp & (1L << 24)) {
                if (wp == VK_CONTROL) m.key = VK_RCONTROL;
                if (wp == VK_MENU) m.key = VK_RMENU;
            }
            if (androidControl && m.kind == KR_INPUT_KEY_DOWN &&
                !android_send_key(m.key, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_RMENU) < 0,
                                  MapVirtualKeyW(m.key, MAPVK_VK_TO_CHAR))) return 0;
            // La tecla puede soltarse después de Ctrl. Emparejar con el DOWN que se envió.
            if (m.kind == KR_INPUT_KEY_UP && !sent.keys[m.key]) {
                if (androidControl) return 0;
                break;
            }
            if (m.kind == KR_INPUT_KEY_DOWN && wp == 'V' && GetKeyState(VK_CONTROL) < 0)
                syncClipboard(g_principal);
            if (send_input(m, viewerGeneration)) {
                sent.record(m);
                return 0;
            }
            break;
        }
        case WM_DROPFILES:
            droppedFiles(hwnd, reinterpret_cast<HDROP>(wp));
            return 0;
        case WM_SIZE:
            positionChat();
            if (wp == SIZE_MINIMIZED) releaseViewer(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            pintarVisor(hwnd, hdc, ps.rcPaint, dibujarVisor);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_MOUSEMOVE: {
            if (pantallaCompleta && static_cast<short>(HIWORD(lp)) <= 3 && !mostrarBarra) {
                mostrarBarra = true;  // llevar el mouse arriba de todo muestra la barra
                SetTimer(hwnd, kTimerBarra, 2500, nullptr);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            viewerMouse(hwnd, msg, wp, lp);
            {
                POINT p{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
                if (PtInRect(&imageRect, p)) {
                    const bool antes = punteroLocalManda(leer_sesion());
                    ultimoMovimientoLocal = GetTickCount();
                    if (!antes && hayCursorRemoto) invalidarImagen(hwnd);  // ocultar el dibujado
                }
            }
            const uint32_t nuevo = viewerButton(lp);
            if (nuevo != hoverVisor) {
                hoverVisor = nuevo;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&t);
            return 0;
        }
        case WM_MOUSELEAVE:
            hoverVisor = 0;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT && hoverVisor) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            if (LOWORD(lp) == HTCLIENT && hayCursorRemoto) {
                // Sobre la imagen, el puntero local toma la forma del remoto (texto, mano, espera…).
                POINT p;
                GetCursorPos(&p);
                ScreenToClient(hwnd, &p);
                if (PtInRect(&imageRect, p)) {
                    SetCursor(LoadCursorW(nullptr, cursor_id(cursorRemoto.shape)));
                    return TRUE;
                }
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_LBUTTONDOWN: case WM_RBUTTONDOWN: case WM_MBUTTONDOWN:
        case WM_RBUTTONUP: case WM_MBUTTONUP: case WM_MOUSEWHEEL:
            viewerMouse(hwnd, msg, wp, lp);
            return 0;
        case WM_LBUTTONUP: {
            const uint32_t button = sent.buttons[1] ? 0 : viewerButton(lp);
            if (button == kFinish) {
                terminar_sesion();
            } else if (button >= kScreens && button <= kDesktopMenu) {
                desktopMenu(hwnd, button);
            } else if (button == kFiles) {
                selectFiles(hwnd, viewerGeneration);
            } else if (button == kChat) {
                showChat(false);
            } else if (button == kFullscreen) {
                alternarPantallaCompleta(hwnd);
            } else if (button) {
                android_navigation(button, [](kr_msg_input key) { return send_input(key, viewerGeneration); });
            } else viewerMouse(hwnd, msg, wp, lp);
            return 0;
        }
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
        hoverVisor = 0;
    }
    if (s.rol == Rol::Viendo && g_visor == nullptr) {
        viewerGeneration = s.generation;
        hayMostrado = hayCursorRemoto = false;
        pantallaCompleta = false;
        mostrarBarra = true;
        ultimoCuadroTick = ultimoMovimientoLocal = 0;
        escalada.liberar();
        buferVisor.liberar();
        medicion = Medicion{};
        androidControl = s.platform == KR_PLATFORM_ANDROID && (s.permisos & KR_PERM_CONTROL);
        imageRect = {};
        wchar_t titulo[96];
        swprintf(titulo, 96, L"Kairos Remote · %ls%ls", s.platform == KR_PLATFORM_ANDROID ? L"Android · " : L"",
                 formatear_codigo(s.otro).c_str());
        g_visor = CreateWindowExW(0, kClaseVisor, titulo, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 1100, 720,
                                  nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        if (!g_visor) { terminar_sesion(); return; }
        DragAcceptFiles(g_visor, files_allowed(s));
        ShowWindow(g_visor, SW_SHOWMAXIMIZED);  // requisito: toda la pantalla
        SetForegroundWindow(g_visor);
    } else if (s.rol != Rol::Viendo && g_visor != nullptr) {
        DestroyWindow(g_visor);
        g_visor = nullptr;
        hoverVisor = 0;
        androidControl = false;
    }
}

// Lo llama la ventana principal al recibir WM_APP_SESION.
void alCambiarSesion(HWND principal, WPARAM fotograma) {
    if (fotograma == 4) {
        std::wstring incoming;
        while (take_chat(incoming, toolsGeneration)) {
            showChat(true);
            if (chatWindow) appendChat(chatWindow, L"Remoto · " + incoming);
        }
        return;
    }
    if (fotograma == 5) { updateProgress(); return; }
    if (fotograma == 2) {
        receiveClipboard(principal);
        return;
    }
    if (fotograma == 3) {
        kr_msg_cursor c{};
        if (remote_cursor(c, viewerGeneration)) {
            const bool cambioForma = !hayCursorRemoto || c.shape != cursorRemoto.shape;
            cursorRemoto = c;
            hayCursorRemoto = true;
            if (g_visor) {
                if (cambioForma) {
                    POINT p;
                    GetCursorPos(&p);
                    if (WindowFromPoint(p) == g_visor) SendMessageW(g_visor, WM_SETCURSOR, reinterpret_cast<WPARAM>(g_visor), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
                }
                if (!punteroLocalManda(leer_sesion())) invalidarImagen(g_visor);
            }
        }
        return;
    }
    if (fotograma) {
        if (g_visor) invalidarImagen(g_visor);
        return;
    }
    const EstadoSesion s = leer_sesion();
    if (s.avisos != ultimoAviso) {
        ultimoAviso = s.avisos;
        feedback = s.aviso;
    } else if (s.rol == Rol::Viendo) {
        feedback = L"Sesión en curso con " + formatear_codigo(s.otro) + L".";
    }
    resetTools(s);
    actualizarAviso(s);
    if (s.rol == Rol::Preparando) {
        if (g_aviso && IsWindowVisible(g_aviso)) start_sharing(s.generation);
        else terminar_sesion();
    }
    watchClipboard(principal, leer_sesion());
    actualizarVisor(s);
    promptNotes();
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
