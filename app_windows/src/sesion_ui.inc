// Ventanas de la sesión remota (diseño "Nébula"). Se incluye en principal.cpp después de home.inc.
//
// Aviso: ventana flotante, siempre visible, del equipo asistido. En modo "solicitud" pregunta si
// acepta (nada se comparte antes); en modo "compartiendo" es el indicador permanente con el botón
// Finalizar (requisito: el receptor ve la sesión y la puede terminar en cualquier momento).
// Visor: ventana hija del técnico con la pantalla remota escalada y el botón Finalizar.

#include "reescalar.h"

const wchar_t kClaseAviso[] = L"KairosRemote.Aviso";
const wchar_t kClaseVisor[] = L"KairosRemote.Visor";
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

constexpr uint32_t kHomeTab = 9;
bool pantallaCompleta = false;
LONG_PTR estiloVisor = 0;
WINDOWPLACEMENT colocacionVisor{sizeof(WINDOWPLACEMENT)};
void arrangeTabs();
void selectTab(uint32_t id);

#include "file_window.inc"
#include "chat_ui.inc"
#include "remote_settings.inc"

struct SessionUI : std::enable_shared_from_this<SessionUI> {
HWND g_visor = nullptr;
std::shared_ptr<FileWindow> managerWindow;
void openManager(const EstadoSesion& state) {
    if (!managerWindow) managerWindow = std::make_shared<FileWindow>();
    managerWindow->open(state, peerLabel);
}
std::wstring peerLabel;
EstadoSesion snapshot() const {
    EstadoSesion state;
    leer_sesion(viewerGeneration, state);
    return state;
}

static constexpr uint32_t kFinish = 1;
static constexpr uint32_t kScreens = 5, kPrivacy = 6, kSystem = 7, kDesktopMenu = 8;
static constexpr UINT_PTR kPrivacyTimer = 53, kTimerBarra = 52;
RectF screenButton, privacyButton, systemButton, desktopButton, settingsButton;
static constexpr uint32_t kRemoteSettings = 10;
static constexpr UINT_PTR kSettingsTimeout = 56;
RemoteSettings remoteSettings;
uint32_t hoverVisor = 0;
bool androidControl = false;
AndroidText androidText;
struct NavigationButton {
    uint32_t key;
    const wchar_t* label;
    Ico icon;
    RectF bounds;
};
NavigationButton navigation[3] = {
    {VK_BROWSER_BACK, L"Atrás", IcoBack, {}},
    {VK_BROWSER_HOME, L"Inicio", IcoInicio, {}},
    {VK_APPS, L"Recientes", IcoRecientes, {}}
};
static constexpr uint32_t kFullscreen = 2;
bool mostrarBarra = true;
REAL barraPx = 0;
uint32_t viewerGeneration = 0;
RectF visorFin, visorPantalla, viewerHome;
RECT imageRect{};
ViewerFrame visible;
Pressed sent;

// ---- Entrada 041: puntero aparte y dibujo rápido -------------------------------------------
static constexpr UINT_PTR kTimerNitidez = 7;   // redibuja con suavizado cuando la imagen se queda quieta
static constexpr DWORD kQuietoMs = 250;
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

#include "session_tools.inc"

// ---- Visor ---------------------------------------------------------------------------------

uint32_t viewerButton(LPARAM lp) {
    const REAL x = static_cast<REAL>(static_cast<short>(LOWORD(lp)));
    const REAL y = static_cast<REAL>(static_cast<short>(HIWORD(lp)));
    if (cancelClip.Contains(x, y)) return kCancelClip;
    if (viewerHome.Contains(x, y)) return kHomeTab;
    if (screenButton.Contains(x, y)) return kScreens;
    if (privacyButton.Contains(x, y)) return kPrivacy;
    if (systemButton.Contains(x, y)) return kSystem;
    if (desktopButton.Contains(x, y)) return kDesktopMenu;
    if (settingsButton.Contains(x, y)) return kRemoteSettings;
    if (chatButton.Contains(x, y)) return kChat;
    if (filesButton.Contains(x, y)) return kFiles;
    if (visorFin.Contains(x, y)) return kFinish;
    if (visorPantalla.Contains(x, y)) return kFullscreen;
    if (androidControl) {
        for (const auto& button : navigation) if (button.bounds.Contains(x, y)) return button.key;
    }
    return 0;
}

void alternarPantallaCompleta(HWND child) {
    HWND hwnd = g_principal;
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
        SetTimer(child, kTimerBarra, 2500, nullptr);
    } else {
        SetWindowLongPtrW(hwnd, GWL_STYLE, estiloVisor);
        SetWindowPlacement(hwnd, &colocacionVisor);
        SetWindowPos(hwnd, nullptr, 0, 0, 0, 0, SWP_FRAMECHANGED | SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER |
                                                    SWP_NOOWNERZORDER);
        pantallaCompleta = false;
        mostrarBarra = true;
        KillTimer(child, kTimerBarra);
    }
    arrangeTabs();
    InvalidateRect(child, nullptr, FALSE);
}

void dibujarVisor(HDC hdc, REAL W, REAL H, const EstadoSesion* preview = nullptr) {
    const EstadoSesion s = preview ? *preview : snapshot();
    const REAL u = std::min(escalaDe(g_visor), W / 330.f);
    if (remoteSettings.visible && settings_allowed(s)) {
        imageRect = {};
        latest_frame(visible, viewerGeneration);
        if (visible.width && (!hayMostrado || ultimoMostrado != visible.sequence)) {
            ultimoMostrado = visible.sequence;
            hayMostrado = true;
            video_shown(visible.sequence, viewerGeneration);
        }
        remoteSettings.paint(hdc, W, H, escalaDe(g_visor), chatId(s.otro, s.quien.empty() ? peerLabel : s.quien));
        return;
    }
    const REAL barra = 52.f * u;
    // En pantalla completa la imagen usa todo el monitor y la barra aparece encima al llevar el
    // mouse arriba de todo.
    const auto& status = preview ? s.clipFiles : shownClip;
    const bool showClip = clipfiles_allowed(s) && !status.text.empty();
    const REAL allBars = barra + (showClip ? 38.f * u : 0.f);
    const REAL reservada = pantallaCompleta ? 0.f : allBars;
    barraPx = pantallaCompleta && !mostrarBarra ? 0.f : allBars;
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
        const REAL available = W - static_cast<REAL>(chat.dockedWidth());  // 056: chat anclado a la derecha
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
    cancelClip = viewerHome = chatButton = filesButton = settingsButton = RectF();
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
    if (showClip) drawClip(g, status, W - static_cast<REAL>(chat.dockedWidth()), barra, u);
    const REAL ic = 30.f * u;
    const bool android = s.platform == KR_PLATFORM_ANDROID;
    const bool screens = desktop_allowed(s, KR_FRAME_MONITORS) && s.screens.count > 1;
    const bool privacy = desktop_allowed(s, KR_FRAME_PRIVACY);
    const bool systemActions = desktop_allowed(s, KR_FRAME_SYSTEM);
    const bool desktop = screens || privacy || systemActions;
    const bool settings = settings_allowed(s);
    const bool collapse = desktop && W < (settings ? 1220.f : 1090.f) * u;
    const bool compact = W < (settings ? 950.f : desktop ? 810.f : androidControl ? 730.f : 640.f) * u;
    const bool iconsOnly = W < (settings ? 728.f : desktop ? 590.f : 460.f) * u;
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
    if (chatButton.Width) chat.badge(g, chatButton, u);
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
    if (settings) addButton(settingsButton, iconsOnly ? 36.f : 103.f, iconsOnly ? L"" : L"Ajustes",
                            IcoAjustes, kRemoteSettings, false);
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
    addButton(viewerHome, left > 260 * u ? 90.f : 36.f, left > 260 * u ? L"Inicio" : L"",
              IcoInicio, kHomeTab, false);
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
    swallowingPaste = false;
    androidText = {};
    moving = previousMove = false;
    KillTimer(hwnd, 1);
    sent.release([this](kr_msg_input m) { send_input(m, viewerGeneration); });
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
    const auto state = snapshot();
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
    if (id == KR_SYSTEM_LOGOFF && kairosAsk(hwnd, L"Cerrar la sesión de Windows",
        L"Se cerrarán los programas abiertos del usuario y terminará la sesión remota. "
        L"Se pueden perder los cambios sin guardar.", {L"Cancelar", L"Cerrar la sesión"}, true) != 1) return;
    send_desktop(generation, id);
}

void desktopNotice(uint32_t op, uint32_t generation) {
    if (!g_visor || generation != viewerGeneration || snapshot().generation != generation) return;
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

static LRESULT CALLBACK procVisor(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_NCCREATE) SetWindowLongPtrW(hwnd, GWLP_USERDATA,
        reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
    auto* ui = reinterpret_cast<SessionUI*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (!ui) return DefWindowProcW(hwnd, msg, wp, lp);
    // Un diálogo modal puede procesar el fin de esta sesión antes de regresar.
    auto keep = ui->shared_from_this();
    return keep->viewerMessage(hwnd, msg, wp, lp);
}

LRESULT viewerMessage(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (remoteSettings.visible) {
        if (msg == WM_LBUTTONUP || (msg == WM_KEYDOWN && wp == VK_ESCAPE)) {
            if (msg == WM_KEYDOWN) remoteSettings.visible = false;
            else remoteSettings.click(LOWORD(lp), HIWORD(lp), viewerGeneration);
            if (remoteSettings.waiting && IsWindow(hwnd)) SetTimer(hwnd, kSettingsTimeout, 1000, nullptr);
            if (!remoteSettings.visible) { hoverVisor = 0; mostrarBarra = true; }
            if (IsWindow(hwnd)) InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        if ((msg >= WM_MOUSEFIRST && msg <= WM_MOUSELAST) || (msg >= WM_KEYFIRST && msg <= WM_KEYLAST)) return 0;
        if (msg == WM_SETCURSOR) return DefWindowProcW(hwnd, msg, wp, lp);
    }
    switch (msg) {
        case WM_ERASEBKGND:
            return 1;
        case WM_TIMER:
            if (wp == kClipTimer) refreshClip(hwnd);
            else if (wp == kSettingsTimeout) {
                if (!remoteSettings.waiting) KillTimer(hwnd, kSettingsTimeout);
                else if (GetTickCount64() - remoteSettings.pendingSince >= 30000) {
                    KillTimer(hwnd, kSettingsTimeout);
                    remoteSettings.waiting = false;
                    remoteSettings.message = L"Sin respuesta. Volvé a abrir Ajustes para consultar el estado.";
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
            } else if (wp == kPrivacyTimer) {
                send_desktop(viewerGeneration, KR_PRIVACY_KEEPALIVE);
            } else if (wp == kTimerNitidez) {
                KillTimer(hwnd, kTimerNitidez);
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (wp == kTimerBarra) {
                POINT c;
                GetCursorPos(&c);
                ScreenToClient(hwnd, &c);
                if (pantallaCompleta && shownClip.text.empty() && c.y > static_cast<LONG>(52.f * escalaDe(hwnd))) {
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
            if (wp == 'V' && swallowingPaste) {
                if (msg == WM_KEYUP || msg == WM_SYSKEYUP) swallowingPaste = false;
                return 0;
            }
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
            if (m.kind == KR_INPUT_KEY_DOWN && wp == 'V' && GetKeyState(VK_CONTROL) < 0) {
                const auto state = snapshot();
                if (clipfiles_allowed(state) && clipfiles::intercept((state.permisos & KR_PERM_CONTROL) != 0,
                        m.key, GetKeyState(VK_CONTROL) < 0, IsClipboardFormatAvailable(CF_HDROP) != FALSE)) {
                    swallowingPaste = true;
                    clipfiles::Paths paths;
                    if (OpenClipboard(g_principal)) {
                        paths = clipfiles::readDrop(static_cast<HDROP>(GetClipboardData(CF_HDROP)));
                        CloseClipboard();
                    }
                    startPaste(hwnd, std::move(paths));
                    return 0;
                }
                pasteClipboard(g_principal, viewerGeneration);
            }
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
            if (wp == SIZE_MINIMIZED) releaseViewer(hwnd);
            chat.place();
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            pintarVisor(hwnd, hdc, ps.rcPaint, [this](HDC dc, REAL w, REAL h) { dibujarVisor(dc, w, h); });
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
                    const bool antes = punteroLocalManda(snapshot());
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
            if (button == kCancelClip) cancel_paste(viewerGeneration);
            else if (button == kRemoteSettings && settings_allowed(snapshot())) {
                releaseViewer(hwnd);
                remoteSettings.visible = true;
                if (!remoteSettings.dirty() && !remoteSettings.waiting) {
                    remoteSettings.loaded = false;
                    remoteSettings.request(viewerGeneration, KR_SETTINGS_GET);
                    if (remoteSettings.waiting) SetTimer(hwnd, kSettingsTimeout, 1000, nullptr);
                }
                InvalidateRect(hwnd, nullptr, FALSE);
            } else if (button == kHomeTab) selectTab(0);
            else if (button == kFinish) {
                terminar_sesion(viewerGeneration);
            } else if (button >= kScreens && button <= kDesktopMenu) {
                desktopMenu(hwnd, button);
            } else if (button == kFiles) {
                const auto state = snapshot();
                if (manager_allowed(state)) openManager(state);
                else selectFiles(hwnd, viewerGeneration);
            } else if (button == kChat) {
                showChat(false);
            } else if (button == kFullscreen) {
                alternarPantallaCompleta(hwnd);
            } else if (button) {
                android_navigation(button, [this](kr_msg_input key) { return send_input(key, viewerGeneration); });
            } else viewerMouse(hwnd, msg, wp, lp);
            return 0;
        }
        case WM_CLOSE:
            terminar_sesion(viewerGeneration);
            return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

bool createViewer(const EstadoSesion& state) {
    androidControl = state.platform == KR_PLATFORM_ANDROID && (state.permisos & KR_PERM_CONTROL);
    g_visor = CreateWindowExW(0, kClaseVisor, peerLabel.c_str(), WS_CHILD | WS_CLIPCHILDREN,
                              0, 0, 1, 1, g_principal, nullptr, GetModuleHandleW(nullptr), this);
    if (g_visor) DragAcceptFiles(g_visor, files_allowed(state));
    if (g_visor && clipfiles_allowed(state)) SetTimer(g_visor, kClipTimer, 125, nullptr);
    return g_visor != nullptr;
}

void closeWindows() {
    if (managerWindow && managerWindow->hwnd) DestroyWindow(managerWindow->hwnd);
    managerWindow.reset();
    chat.destroy();
    if (progressWindow) DestroyWindow(progressWindow);
    if (g_visor) DestroyWindow(g_visor);
    g_visor = progressWindow = nullptr;
    buferVisor.liberar();
    escalada.liberar();
}

void event(WPARAM fotograma) {
    if (fotograma == 6) {
        kr_msg_settings m{};
        while (take_settings(viewerGeneration, m)) {
            if (m.op == KR_SETTINGS_GET) send_settings(viewerGeneration, currentSettings());
            else if (m.op == KR_SETTINGS_APPLY) {
                const auto result = applyRemote(m);
                send_settings(viewerGeneration, currentSettings(&m, result));
            } else if (m.op == KR_SETTINGS_ACCESS) {
                const auto result = applyRemoteAccess(m);
                SecureZeroMemory(m.detail, sizeof m.detail);
                kr_msg_settings request{};
                request.op = KR_SETTINGS_APPLY;
                addSetting(request, 8, 0);
                send_settings(viewerGeneration, currentSettings(&request, result));
            } else if (m.op == KR_SETTINGS_CHECK) {
                if (!remoteSettings.checking && check_update(true, true)) remoteSettings.checking = true;
                else {
                    kr_msg_settings reply{};
                    reply.op = KR_SETTINGS_CHECKED;
                    strcpy_s(reply.detail, "Panel no disponible o consulta en curso.");
                    send_settings(viewerGeneration, reply);
                }
            } else {
                remoteSettings.receive(m);
                if (g_visor) KillTimer(g_visor, kSettingsTimeout);
                if (g_visor) InvalidateRect(g_visor, nullptr, FALSE);
            }
        }
        return;
    }
    if (fotograma == 4) {
        std::wstring incoming;
        while (take_chat(incoming, viewerGeneration)) {
            showChat(true);
            chat.append(incoming, false);
        }
        return;
    }
    if (fotograma == 5) { updateProgress(); return; }
    if (fotograma == 3) {
        kr_msg_cursor c{};
        if (remote_cursor(c, viewerGeneration)) {
            const bool cambioForma = !hayCursorRemoto || c.shape != cursorRemoto.shape;
            cursorRemoto = c;
            hayCursorRemoto = true;
            if (g_visor) {
                if (remoteSettings.visible) return;
                if (cambioForma) {
                    POINT p;
                    GetCursorPos(&p);
                    if (WindowFromPoint(p) == g_visor) SendMessageW(g_visor, WM_SETCURSOR, reinterpret_cast<WPARAM>(g_visor), MAKELPARAM(HTCLIENT, WM_MOUSEMOVE));
                }
                if (!punteroLocalManda(snapshot())) invalidarImagen(g_visor);
            }
        }
        return;
    }
    if (fotograma && g_visor) {
        if (IsWindowVisible(g_visor) && !remoteSettings.visible) invalidarImagen(g_visor);
        else {
            // Descartar el cuadro anterior de una pestaña oculta sin frenar al emisor.
            latest_frame(visible, viewerGeneration);
            if (visible.width) video_shown(visible.sequence, viewerGeneration);
        }
        return;
    }
}
};

std::map<uint32_t, std::shared_ptr<SessionUI>> views;

struct NotePrompt {
    SessionId wire{};
    std::wstring title, device, when;
};
std::wstring knownName(uint32_t code);

// Entrada 056: registro de la asistencia al terminar, con el diseño de Kairos Remote. Etiquetas rápidas y
// texto libre; se guarda en el historial del panel (Sesiones y ficha del equipo) con fecha y hora de la sesión.
struct NoteWindow {
    static constexpr const wchar_t* kTags[] = {L"Instalación", L"Actualización", L"Configuración", L"Impresora",
                                               L"Red / Internet", L"Correo", L"Mantenimiento", L"Capacitación"};
    static constexpr int kTagCount = 8;
    NotePrompt* prompt = nullptr;
    bool selected[kTagCount]{};
    bool saving = false, failed = false;
    RectF tags[kTagCount], field, save, skip;
    HBRUSH brush = nullptr;
    HWND window = nullptr;

    std::wstring composed() const {
        wchar_t raw[2001]{};
        if (window) GetDlgItemTextW(window, 222, raw, 2001);
        std::wstring text(raw), labels;
        for (int i = 0; i < kTagCount; ++i) if (selected[i]) labels += (labels.empty() ? L"" : L", ") + std::wstring(kTags[i]);
        const bool empty = text.find_first_not_of(L" \r\n\t") == std::wstring::npos;
        if (labels.empty()) return empty ? std::wstring() : text;
        return L"[" + labels + L"]" + (empty ? L"" : L"\r\n" + text);
    }
    void layout(REAL w, REAL h, REAL u) {
        REAL x = 24 * u, y = 128 * u;
        for (int i = 0; i < kTagCount; ++i) {
            const REAL width = (std::wcslen(kTags[i]) * 7.4f + 30) * u;
            if (x + width > w - 24 * u) { x = 24 * u; y += 40 * u; }
            tags[i] = RectF(x, y, width, 32 * u);
            x += width + 8 * u;
        }
        field = RectF(24 * u, y + 72 * u, w - 48 * u, h - y - 72 * u - 84 * u);
        save = RectF(w - 24 * u - 214 * u, h - 66 * u, 214 * u, 44 * u);
        skip = RectF(save.X - 12 * u - 120 * u, save.Y, 120 * u, 44 * u);
    }
    void paint(HDC dc, REAL w, REAL h) {
        const REAL u = escalaDe(window);
        layout(w, h, u);
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        const wchar_t* font = L"Segoe UI";
        LinearGradientBrush base(RectF(0, 0, w, h), rgb(0x0c203c), rgb(0x040a16), LinearGradientModeVertical);
        g.FillRectangle(&base, 0.f, 0.f, w, h);
        cajaIcono(g, RectF(24 * u, 22 * u, 46 * u, 46 * u), IcoCheck, accent());
        texto(g, L"REGISTRO DE LA ASISTENCIA", font, FontStyleBold, 11 * u, kAcento, RectF(84 * u, 20 * u, w - 108 * u, 20 * u),
              StringAlignmentNear);
        texto(g, prompt ? prompt->device : L"", font, FontStyleBold, 19 * u, kTexto, RectF(84 * u, 38 * u, w - 108 * u, 30 * u),
              StringAlignmentNear, true);
        texto(g, prompt ? prompt->when : L"", font, FontStyleRegular, 12.5f * u, kTenue, RectF(84 * u, 66 * u, w - 108 * u, 20 * u),
              StringAlignmentNear);
        texto(g, L"¿Qué se hizo? Elegí una o más etiquetas y, si querés, agregá un detalle.", font, FontStyleRegular,
              13 * u, kTexto, RectF(24 * u, 98 * u, w - 48 * u, 22 * u), StringAlignmentNear);
        for (int i = 0; i < kTagCount; ++i) {
            const RectF& r = tags[i];
            GraphicsPath pill;
            redondeado(pill, r.X, r.Y, r.Width, r.Height, r.Height / 2);
            if (selected[i]) {
                LinearGradientBrush on(r, rgb(0x49f2f1), rgb(0x38adff), LinearGradientModeHorizontal);
                g.FillPath(&on, &pill);
            } else {
                SolidBrush off(rgb(0x0e2440));
                g.FillPath(&off, &pill);
                Pen edge(rgb(0x2b5a86), 1);
                g.DrawPath(&edge, &pill);
            }
            texto(g, kTags[i], font, FontStyleBold, 12.5f * u, selected[i] ? 0x031c30u : kTexto, r, StringAlignmentCenter);
        }
        texto(g, L"Detalle (opcional)", font, FontStyleBold, 12 * u, kTenue,
              RectF(24 * u, field.Y - 24 * u, w - 48 * u, 20 * u), StringAlignmentNear);
        fieldSurface(g, field, window && GetFocus() == GetDlgItem(window, 222));
        const std::wstring status = saving ? L"Guardando en el panel…" :
            failed ? L"No se pudo guardar. Podés volver a intentarlo." :
            L"Queda en el historial del equipo en el panel.";
        texto(g, status, font, FontStyleRegular, 12 * u, failed ? kRojo : kTenue,
              RectF(24 * u, save.Y, skip.X - 36 * u, save.Height), StringAlignmentNear);
        botonMarca(g, skip, L"Omitir", IcoCruz, false, false, 13.5f * u, saving);
        botonMarca(g, save, L"Guardar en el historial", IcoCheck, true, false, 13.5f * u, saving || composed().empty());
    }
    void submit() {
        const auto text = composed();
        if (saving || text.empty()) { SetFocus(GetDlgItem(window, 222)); return; }
        if (!prompt || !save_note(prompt->wire.data(), utf8(text.substr(0, 2000)))) { failed = true; InvalidateRect(window, nullptr, FALSE); return; }
        saving = true;
        failed = false;
        EnableWindow(GetDlgItem(window, 222), FALSE);
        SetTimer(window, 1, 200, nullptr);
        InvalidateRect(window, nullptr, FALSE);
    }
    static INT_PTR CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        if (msg == WM_INITDIALOG) SetWindowLongPtrW(hwnd, DWLP_USER, lp);
        auto* self = reinterpret_cast<NoteWindow*>(GetWindowLongPtrW(hwnd, DWLP_USER));
        return self ? self->handle(hwnd, msg, wp, lp) : FALSE;
    }
    INT_PTR handle(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
        switch (msg) {
        case WM_INITDIALOG: {
            window = hwnd;
            kairosWindowFrame(hwnd);
            SetWindowTextW(hwnd, (L"Kairos Remote · " + (prompt ? prompt->title : std::wstring(L"Registro de la asistencia"))).c_str());
            for (int id : {221, IDOK, IDCANCEL}) ShowWindow(GetDlgItem(hwnd, id), SW_HIDE);
            brush = CreateSolidBrush(RGB(7, 18, 36));
            const HWND edit = GetDlgItem(hwnd, 222);
            SetWindowLongPtrW(edit, GWL_EXSTYLE, GetWindowLongPtrW(edit, GWL_EXSTYLE) & ~WS_EX_CLIENTEDGE);
            SetWindowLongPtrW(edit, GWL_STYLE, GetWindowLongPtrW(edit, GWL_STYLE) & ~WS_BORDER);
            SendMessageW(edit, EM_SETLIMITTEXT, 1900, 0);
            const REAL u = escalaDe(hwnd);
            RECT work{};
            SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0);
            const int w = std::min<int>(work.right - work.left, static_cast<int>(600 * u));
            const int h = std::min<int>(work.bottom - work.top, static_cast<int>(500 * u));
            SetWindowPos(hwnd, nullptr, (work.left + work.right - w) / 2, (work.top + work.bottom - h) / 2, w, h, SWP_NOZORDER);
            RECT client{};
            GetClientRect(hwnd, &client);
            layout(static_cast<REAL>(client.right), static_cast<REAL>(client.bottom), u);
            MoveWindow(edit, static_cast<int>(field.X + 10 * u), static_cast<int>(field.Y + 8 * u),
                       static_cast<int>(field.Width - 20 * u), static_cast<int>(field.Height - 16 * u), TRUE);
            SetFocus(edit);
            return FALSE;
        }
        case WM_CTLCOLOREDIT: case WM_CTLCOLORSTATIC:
            SetTextColor(reinterpret_cast<HDC>(wp), RGB(238, 246, 255));
            SetBkColor(reinterpret_cast<HDC>(wp), RGB(7, 18, 36));
            return reinterpret_cast<INT_PTR>(brush);
        case WM_ERASEBKGND: return TRUE;
        case WM_PAINT: {
            PAINTSTRUCT ps{};
            HDC dc = BeginPaint(hwnd, &ps);
            pintarCon(hwnd, dc, [this](HDC mem, REAL w, REAL h) { paint(mem, w, h); });
            EndPaint(hwnd, &ps);
            return TRUE;
        }
        case WM_LBUTTONUP: {
            const REAL x = static_cast<short>(LOWORD(lp)), y = static_cast<short>(HIWORD(lp));
            if (saving) return TRUE;
            for (int i = 0; i < kTagCount; ++i) if (tags[i].Contains(x, y)) selected[i] = !selected[i];
            if (save.Contains(x, y)) submit();
            else if (skip.Contains(x, y)) EndDialog(hwnd, IDCANCEL);
            else if (field.Contains(x, y)) SetFocus(GetDlgItem(hwnd, 222));
            InvalidateRect(hwnd, nullptr, FALSE);
            return TRUE;
        }
        case WM_COMMAND:
            if (LOWORD(wp) == 222) { InvalidateRect(hwnd, nullptr, FALSE); return TRUE; }
            if (LOWORD(wp) == IDOK) return TRUE;  // Enter escribe una línea nueva en el detalle
            if (LOWORD(wp) != IDCANCEL) break;
            [[fallthrough]];
        case WM_CLOSE:
            if (!saving) EndDialog(hwnd, IDCANCEL);
            return TRUE;
        case WM_TIMER: {
            if (wp != 1) break;
            const auto result = note_result();
            if (result == NoteResult::Pending) return TRUE;
            KillTimer(hwnd, 1);
            saving = false;
            if (result == NoteResult::Saved) { EndDialog(hwnd, IDOK); return TRUE; }
            failed = true;
            EnableWindow(GetDlgItem(hwnd, 222), TRUE);
            InvalidateRect(hwnd, nullptr, FALSE);
            return TRUE;
        }
        case WM_DESTROY:
            if (brush) DeleteObject(brush);
            brush = nullptr;
            window = nullptr;
            break;
        }
        return FALSE;
    }
};

// Se conserva para las pruebas del diálogo (límite del detalle).
INT_PTR CALLBACK noteProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) { SendDlgItemMessageW(hwnd, 222, EM_SETLIMITTEXT, 2000, 0); return TRUE; }
    if (msg == WM_CLOSE || (msg == WM_COMMAND && (LOWORD(wp) == IDCANCEL || LOWORD(wp) == IDOK))) {
        EndDialog(hwnd, IDCANCEL);
        return TRUE;
    }
    (void)lp;
    return FALSE;
}

void promptNotes() {
    NotePrompt prompt;
    FinishedSession ended;
    if (noteOpen || (!IsWindowVisible(g_principal) && !saliendo)) return;
    while (take_finished(ended)) {
        prompt.wire = ended.wire;
        prompt.device = ended.name.empty() ? knownName(ended.code) : ended.name;
        prompt.title = L"Registro de la asistencia · " + prompt.device;
        SYSTEMTIME t{};
        GetLocalTime(&t);
        wchar_t when[96]{};
        swprintf_s(when, L"Sesión finalizada el %02u/%02u/%04u a las %02u:%02u  ·  ID %s", t.wDay, t.wMonth, t.wYear,
                   t.wHour, t.wMinute, formatear_codigo(ended.code).c_str());
        prompt.when = when;
        NoteWindow note;
        note.prompt = &prompt;
        noteOpen = true;
        DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(220), g_principal,
                        NoteWindow::proc, reinterpret_cast<LPARAM>(&note));
        noteOpen = false;
    }
}

#include "notice.inc"
#include "tabs.inc"

void registrarVentanasSesion(HINSTANCE instancia) {
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof wc;
    wc.hInstance = instancia;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(instancia, MAKEINTRESOURCEW(1));
    wc.lpfnWndProc = Notice::procAviso;
    wc.lpszClassName = kClaseAviso;
    wc.style = CS_DROPSHADOW;
    RegisterClassExW(&wc);
    wc.style = 0;
    wc.lpfnWndProc = SessionUI::procVisor;
    wc.lpszClassName = kClaseVisor;
    RegisterClassExW(&wc);
}

void refreshBadges() {
    if (localBar.g_aviso) InvalidateRect(localBar.g_aviso, nullptr, FALSE);
    for (const auto& view : views)
        if (view.second->g_visor) InvalidateRect(view.second->g_visor, nullptr, FALSE);
}
