// Kairos Remote para Windows (Vista SP2 a 11, x86 y x64): ventana principal.
//
// Muestra el ID del equipo y el estado de conexión con el panel, maximizada y adaptada a
// cualquier tamaño y DPI (diseño «Nébula», ver diseno_kairos_remote/GUIA-INTERFAZ.md). El alta y la señal
// corren en trabajador.cpp y las sesiones remotas en sesion.cpp. Opciones de línea de comandos
// (pruebas y soporte):
//   --panel URL         panel distinto del de producción (http:// solo hacia este equipo)
//   --relay URL         servicio de sesiones (tls://host:puerto; tcp:// solo hacia este equipo).
//                       Si no se indica: el servidor del panel en el puerto 8443
//   --ca-prueba ARCHIVO raíces PEM de prueba; solo se aceptan junto con un panel local
//   --clave-alta CLAVE  cabecera X-Kairos-Alta, si el panel la exige
//   --datos CARPETA     carpeta de datos distinta (pruebas)
#include "identidad.h"
#include "installation.h"
#include "inventario.h"
#include "raices_panel.h"
#include "sesion.h"
#include "control.h"
#include "teclado_android.h"
#include "trabajador.h"
#include "changelog.h"

#include <windows.h>
#include <objidl.h>
#include <shellapi.h>
#include <commdlg.h>
#include "clipfiles.h"

#include <algorithm>
namespace Gdiplus {
using std::max;
using std::min;
}  // namespace Gdiplus
#pragma warning(push, 3)
#include <gdiplus.h>
#pragma warning(pop)

#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <tuple>
#include <string>
#include <vector>

#ifndef WM_DPICHANGED
#define WM_DPICHANGED 0x02E0
#endif

namespace {

using namespace Gdiplus;

const wchar_t kClase[] = L"KairosRemote.Principal";
const wchar_t kPanelProduccion[] = L"https://kairosremote.grupokairosarg.com";
constexpr UINT WM_APP_ESTADO = WM_APP + 1;
constexpr UINT WM_APP_SESION = WM_APP + 2;

Configuracion g_config;
ConfigSesiones g_sesiones;
RectF boton;
bool prueba = false;
bool background = false, uninstallRequested = false, standardLaunch = true;
// Entrada 042: la copia instalada se actualizó mientras estaba abierta.
UINT g_msgActualizado = 0;
constexpr UINT_PTR kTimerReinicio = 42;
bool noteOpen = false;
bool relanzar = false, relanzarVisible = true;
ULONGLONG trayNoticeUntil = 0;

// "0.5.0.0" -> "0.5.0"
std::wstring versionCorta(const std::wstring& v) {
    return v.size() > 2 && v.compare(v.size() - 2, 2, L".0") == 0 ? v.substr(0, v.size() - 2) : v;
}

// Se reinicia en la versión nueva solo cuando no hay una sesión en curso: así se puede
// actualizar a distancia sin perder el control.
bool reiniciarSiLibre(HWND hwnd) {
    if (!leer_sesiones().empty() || noteOpen || GetTickCount64() < trayNoticeUntil) return false;
    KillTimer(hwnd, kTimerReinicio);
    relanzar = true;
    relanzarVisible = IsWindowVisible(hwnd) != FALSE;
    DestroyWindow(hwnd);
    return true;
}
bool profileIntegration = false;
constexpr UINT kTray = WM_APP + 4;

// Entrada 050: el ícono de la bandeja está siempre, como en AnyDesk o TeamViewer. Cerrar la ventana la oculta y
// el equipo sigue conectado al relay para recibir asistencia; se sale desde el menú del ícono.
UINT g_msgBarraTareas = 0;   // «TaskbarCreated»: el Explorador se reinició y hay que volver a poner el ícono
bool enBandeja = false, saliendo = false;
uint32_t codigoBandeja = 0;
enum : UINT { kMenuAbrir = 1, kMenuCopiar, kMenuActualizar, kMenuSalir };
bool trayUpdate = false;

bool takeTrayResult(const Vista& view) {
    if (!trayUpdate || view.updateBusy) return false;
    trayUpdate = false;
    return true;
}

std::wstring textoBandeja(uint32_t codigo) {
    if (!codigo) return L"Kairos Remote";
    wchar_t t[64];
    swprintf_s(t, L"Kairos Remote · ID %03u %03u %03u", codigo / 1000000, codigo / 1000 % 1000, codigo % 1000);
    return t;
}

bool tray(HWND window, DWORD action, const wchar_t* aviso = nullptr,
          const wchar_t* title = L"Kairos Remote sigue disponible") {
    NOTIFYICONDATAW info{};
    info.cbSize = NOTIFYICONDATAW_V2_SIZE;
    info.hWnd = window;
    info.uID = 1;
    info.uFlags = NIF_ICON | NIF_TIP | NIF_MESSAGE;
    info.uCallbackMessage = kTray;
    info.hIcon = LoadIconW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(1));
    wcscpy_s(info.szTip, textoBandeja(codigoBandeja).c_str());
    if (aviso) {
        info.uFlags |= NIF_INFO;
        info.dwInfoFlags = NIIF_INFO;
        info.uTimeout = 8000;
        wcsncpy_s(info.szInfoTitle, title, _TRUNCATE);
        wcsncpy_s(info.szInfo, aviso, _TRUNCATE);
    }
    return Shell_NotifyIconW(action, &info) != FALSE;
}
bool copiado = false;
Image* logo = nullptr;
IStream* datosLogo = nullptr;

void cargar_logo(HINSTANCE instancia) {
    HRSRC r = FindResourceW(instancia, MAKEINTRESOURCEW(2), RT_RCDATA);
    if (!r) return;
    DWORD n = SizeofResource(instancia, r);
    const void* src = LockResource(LoadResource(instancia, r));
    if (!src || CreateStreamOnHGlobal(nullptr, TRUE, &datosLogo) != S_OK) return;
    LARGE_INTEGER inicio = {};
    if (datosLogo->Write(src, n, nullptr) != S_OK ||
        datosLogo->Seek(inicio, STREAM_SEEK_SET, nullptr) != S_OK) return;
    logo = Image::FromStream(datosLogo);
}

// ---- Paleta "Nébula" (la misma del panel web): azul noche, vidrio y cian del logotipo ----

Color rgb(uint32_t v, BYTE a = 255) {
    return Color(a, static_cast<BYTE>(v >> 16), static_cast<BYTE>(v >> 8), static_cast<BYTE>(v));
}
const uint32_t kFondo = 0x040a16, kFondoLuz = 0x0d2c55, kBarra = 0x081429, kLinea = 0x1b3150, kTarjeta = 0x0b1a33,
               kTexto = 0xeef6ff, kTenue = 0x93abc8, kAcento = 0x00e5ff;

struct Chip {
    const wchar_t* texto;
    uint32_t fondo, borde, letra, punto;
};

struct Presentacion {
    Chip chip;
    std::wstring detalle;
};

Presentacion presentar(const Vista& v) {
    const Chip verde = {L"En línea", 0x082a26, 0x1a6b56, 0x5cffc8, 0x19e3a0};
    const Chip cian = {L"Conectando", 0x072338, 0x1b5a7a, 0x8ff6ff, 0x00e5ff};
    const Chip ambar = {L"Sin conexión", 0x2a200a, 0x6b5120, 0xffd27a, 0xffae1a};
    const Chip rojo = {L"", 0x2e0c16, 0x7a2236, 0xff9aae, 0xff3b5c};
    Presentacion p{cian, L""};
    switch (v.estado) {
        case Estado::Iniciando:
            p.chip.texto = L"Iniciando";
            p.detalle = L"Preparando la identidad de este equipo…";
            break;
        case Estado::Conectando:
            p.detalle = L"Conectando con el panel de soporte…";
            break;
        case Estado::EnLinea:
            p.chip = verde;
            p.detalle = leer_sesion().relay == EstadoRelay::Conectado
                            ? L"Listo para recibir asistencia. Compartí este ID con tu técnico."
                            : L"Registrado en el panel. Conectando con el servicio de sesiones…";
            break;
        case Estado::SinConexion:
            p.chip = ambar;
            p.detalle = v.http_status != 0 ? L"El panel no está disponible en este momento. Se reintenta solo."
                                           : L"No hay conexión con el panel. Se reintenta automáticamente.";
            break;
        case Estado::Seguridad:
            p.chip = rojo;
            p.chip.texto = L"Conexión no segura";
            p.detalle = L"No se pudo verificar la identidad del panel. No se envió ningún dato.";
            break;
        case Estado::DadoDeBaja:
            p.chip = rojo;
            p.chip.texto = L"Dado de baja";
            p.detalle = L"Este equipo fue dado de baja en el panel. Consultá con soporte.";
            break;
        case Estado::Rechazado: {
            p.chip = rojo;
            p.chip.texto = L"Rechazado";
            wchar_t t[128];
            swprintf(t, 128, L"El panel rechazó el registro (HTTP %d). Se reintentará más tarde.", v.http_status);
            p.detalle = t;
            break;
        }
        case Estado::ErrorLocal:
            p.chip = rojo;
            p.chip.texto = L"Error local";
            p.detalle = L"No se pudo guardar la identidad del equipo en este usuario de Windows.";
            break;
    }
    return p;
}

std::wstring formatear_codigo(uint32_t c) {
    if (c == 0) return L"--- --- ---";
    wchar_t t[16];
    swprintf(t, 16, L"%03u %03u %03u", c / 1000000u, (c / 1000u) % 1000u, c % 1000u);
    return t;
}

// ---- Dibujo -------------------------------------------------------------------------

void redondeado(GraphicsPath& path, REAL x, REAL y, REAL w, REAL h, REAL r) {
    r = std::min(r, std::min(w, h) / 2);
    const REAL d = r * 2;
    path.AddArc(x, y, d, d, 180, 90);
    path.AddArc(x + w - d, y, d, d, 270, 90);
    path.AddArc(x + w - d, y + h - d, d, d, 0, 90);
    path.AddArc(x, y + h - d, d, d, 90, 90);
    path.CloseFigure();
}

// Recursos del hilo de interfaz. Los límites evitan acumular tamaños durante un arrastre.
using FontKey = std::tuple<std::wstring, INT, REAL>;
std::map<FontKey, std::unique_ptr<Font>> fonts;
std::map<std::tuple<FontKey, std::wstring, bool>, RectF> measurements;
std::unique_ptr<StringFormat> formats[2][3];

const Font* uiFont(const wchar_t* family, INT style, REAL size) {
    const FontKey key(family, style, size);
    const auto found = fonts.find(key);
    if (found != fonts.end()) return found->second.get();
    if (fonts.size() >= 96) fonts.clear();
    auto& font = fonts[key];
    font = std::make_unique<Font>(family, size, style, UnitPixel);
    return font.get();
}

const StringFormat* uiFormat(StringAlignment align, bool single = false) {
    auto& format = formats[single ? 1 : 0][align];
    if (!format) {
        format = std::make_unique<StringFormat>();
        format->SetAlignment(align);
        format->SetLineAlignment(StringAlignmentCenter);
        format->SetTrimming(StringTrimmingEllipsisCharacter);
        if (single) format->SetFormatFlags(StringFormatFlagsNoWrap);
    }
    return format.get();
}

RectF measureText(Graphics& g, const std::wstring& text, const wchar_t* family, INT style, REAL size,
                  bool typographic = false) {
    const auto key = std::make_tuple(FontKey(family, style, size), text, typographic);
    const auto found = measurements.find(key);
    if (found != measurements.end()) return found->second;
    if (measurements.size() >= 384) measurements.clear();
    RectF box;
    if (g.MeasureString(text.c_str(), -1, uiFont(family, style, size), PointF(0, 0),
                        typographic ? StringFormat::GenericTypographic() : nullptr, &box) == Ok)
        measurements.emplace(key, box);
    return box;
}

REAL ajustar(Graphics& g, const std::wstring& texto, const wchar_t* familia, INT estilo, REAL tam, REAL ancho) {
    for (int i = 0; i < 12; ++i) {
        if (measureText(g, texto, familia, estilo, tam).Width <= ancho) break;
        tam *= 0.9f;
    }
    return tam;
}

void texto(Graphics& g, const std::wstring& t, const wchar_t* familia, INT estilo, REAL tam, uint32_t color,
           const RectF& caja, StringAlignment horizontal, bool single = false) {
    SolidBrush b(rgb(color));
    g.DrawString(t.c_str(), -1, uiFont(familia, estilo, tam), caja, uiFormat(horizontal, single), &b);
}

#include "access_ui.inc"
#include "preferences.inc"

struct Surface {
    HDC dc = nullptr;
    HBITMAP bmp = nullptr;
    HGDIOBJ previous = nullptr;
    int w = 0, h = 0;

    void reset() {
        if (dc) {
            SelectObject(dc, previous);
            DeleteDC(dc);
        }
        if (bmp) DeleteObject(bmp);
        *this = {};
    }

    bool create(HDC reference, int width, int height) {
        reset();
        dc = CreateCompatibleDC(reference);
        bmp = dc ? CreateCompatibleBitmap(reference, width, height) : nullptr;
        previous = bmp ? SelectObject(dc, bmp) : nullptr;
        if (!previous) {
            reset();
            return false;
        }
        w = width;
        h = height;
        return true;
    }
} respaldo, backdrop, decoration, plainHeader;

// Las piezas no se superponen. Se guarda solo la página actual y se recompone
// cada pieza sobre el fondo limpio, aun si la ventana pide un recorte pequeño.
using PieceKey = std::tuple<REAL, REAL, REAL, REAL, uint32_t>;
std::map<int, PieceKey> pieces;
int decoratedPage = -1;
int page = 0;

template<class Paint>
void cachedPiece(Graphics& g, int slot, RectF box, uint32_t variant, Paint paint) {
    if (!backdrop.dc) { paint(g); return; }
    if (decoratedPage != page) {
        pieces.clear();
        decoratedPage = page;
    }
    if (!decoration.dc && !decoration.create(backdrop.dc, backdrop.w, backdrop.h)) {
        paint(g);
        return;
    }
    const int x = std::max(0, static_cast<int>(std::floor(box.X)) - 2);
    const int y = std::max(0, static_cast<int>(std::floor(box.Y)) - 2);
    const int w = std::min(backdrop.w, static_cast<int>(std::ceil(box.GetRight())) + 2) - x;
    const int h = std::min(backdrop.h, static_cast<int>(std::ceil(box.GetBottom())) + 2) - y;
    const auto key = std::make_tuple(box.X, box.Y, box.Width, box.Height, variant);
    if (pieces.find(slot) == pieces.end() || pieces[slot] != key) {
        if (!BitBlt(decoration.dc, x, y, w, h, backdrop.dc, x, y, SRCCOPY)) { paint(g); return; }
        Graphics layer(decoration.dc);
        layer.SetSmoothingMode(SmoothingModeAntiAlias);
        layer.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        layer.SetClip(Rect(x, y, w, h));
        paint(layer);
        pieces[slot] = key;
    }
    HDC out = g.GetHDC();
    const bool copied = out && BitBlt(out, x, y, w, h, decoration.dc, x, y, SRCCOPY);
    if (out) g.ReleaseHDC(out);
    if (!copied) paint(g);
}

bool openTab(uint32_t code, const char* password, size_t size);
#include "home.inc"

#include "clipboard.inc"
void drawBackground(Graphics& g, REAL W, REAL H, REAL s);
#include "sesion_ui.inc"
#include "changelog_ui.inc"
#include "settings_ui.inc"
#include "dialogs.inc"

void drawBackground(Graphics& g, REAL W, REAL H, REAL s) {
    // Fondo: degradado azul noche, brillo cian arriba a la derecha y retícula tenue.
    {
        RectF todo(0, 0, W, H);
        LinearGradientBrush fondo(todo, rgb(0x071228), rgb(kFondo), LinearGradientModeVertical);
        g.FillRectangle(&fondo, todo);
    }
    if (!groups[1].fields[2].value) {
        GraphicsPath luz;
        luz.AddEllipse(W * 0.85f - W * 0.55f, -H * 0.75f, W * 1.1f, H * 1.25f);
        PathGradientBrush brillo(&luz);
        brillo.SetCenterColor(rgb(kFondoLuz));
        Color borde = rgb(kFondo, 0);
        INT n = 1;
        brillo.SetSurroundColors(&borde, &n);
        g.FillPath(&brillo, &luz);
        const REAL paso = std::max(36.f, 44.f * s);
        for (REAL x = 0; x < W; x += paso) {
            const BYTE alfa = static_cast<BYTE>(std::max(0.f, 14.f * (x / W)));
            Pen reja(rgb(0x78beff, alfa), 1.f);
            g.DrawLine(&reja, x, 0.f, x, H * 0.55f);
        }
        for (REAL y = 0; y < H * 0.55f; y += paso) {
            LinearGradientBrush d(PointF(0, y), PointF(W, y), rgb(0x78beff, 0), rgb(0x78beff, 16));
            Pen reja(&d, 1.f);
            g.DrawLine(&reja, 0.f, y, W, y);
        }
    }
}

Vista paintedView;

void dibujar(HDC hdc, int ancho, int alto, const Vista* preview = nullptr) {
    if (ancho <= 0 || alto <= 0) return;
    const Vista v = preview ? *preview : leer_vista();
    if (!preview) paintedView = v;
    const REAL W = static_cast<REAL>(ancho), H = static_cast<REAL>(alto);
    const REAL s = std::clamp(std::min(W / 1366.f, H / 768.f) * 1.15f, .5f, 2.8f);
    const HomeLayout layout(W, H);
    static std::tuple<uint32_t, int, REAL> previousKey;
    const bool waves = !layout.angosto && !groups[Appearance].fields[2].value;
    const auto key = std::make_tuple(accent(), groups[Appearance].fields[2].value, waves ? layout.wave.X : 0.f);
    if (backdrop.w != ancho || backdrop.h != alto || previousKey != key) {
        decoration.reset();
        plainHeader.reset();
        pieces.clear();
        if (backdrop.create(hdc, ancho, alto)) {
            {
                Graphics base(backdrop.dc);
                base.SetSmoothingMode(SmoothingModeAntiAlias);
                drawBackground(base, W, H, s);
            }
            // Ajustes comparte el fondo, pero no muestra las ondas.
            if (waves && plainHeader.create(hdc, ancho, static_cast<int>(std::ceil(layout.wave.Height))) &&
                BitBlt(plainHeader.dc, 0, 0, ancho, plainHeader.h, backdrop.dc, 0, 0, SRCCOPY)) {
                Graphics base(backdrop.dc);
                base.SetSmoothingMode(SmoothingModeAntiAlias);
                paintSignal(base, layout.wave, accent());
            } else plainHeader.reset();
            previousKey = key;
        }
    }
    bool copied = backdrop.dc && BitBlt(hdc, 0, 0, ancho, alto, backdrop.dc, 0, 0, SRCCOPY);
    if (copied && settingsOpen && plainHeader.dc)
        copied = BitBlt(hdc, 0, 0, ancho, plainHeader.h, plainHeader.dc, 0, 0, SRCCOPY) != FALSE;
    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    if (!copied) drawBackground(g, W, H, s);
    if (waves && !settingsOpen && (!copied || !plainHeader.dc)) paintSignal(g, layout.wave, accent());

    if (destinationPassword && (settingsOpen || page) && (GetWindowLongW(destinationPassword, GWL_STYLE) & WS_VISIBLE)) {
        SendMessageW(destinationPassword, EM_SETPASSWORDCHAR, L'•', 0);
        ShowWindow(destinationPassword, SW_HIDE);
    }
    if (!settingsOpen) {
        paintHome(g, W, H, v, presentar(v), layout, hdc);
        if (destinationPassword && !page) {
            const int size = static_cast<int>(std::clamp(passwordBox.Height * .42f, 10.f, 21.f));
            if (size != homeSize) {
                HFONT font = editFont(size);
                SendMessageW(destinationPassword, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
                if (homeFont) DeleteObject(homeFont);
                homeFont = font;
                homeSize = size;
            }
            static RectF previousBox;
            auto offsetBox = passwordBox;
            offsetBox.Y += homeOffset;
            if (!previousBox.Equals(offsetBox) || !(GetWindowLongW(destinationPassword, GWL_STYLE) & WS_VISIBLE)) {
                positionEdit(destinationPassword, offsetBox, homeEye.Width + 4, size);
                previousBox = offsetBox;
            }
        }
        return;
    }

    // Ajustes: barra superior con la marca y el estado.
    const REAL barra = std::max(52.0f, std::min(68.f,60.0f * s));
    SolidBrush bBarra(rgb(kBarra, 235));
    g.FillRectangle(&bBarra, 0.0f, 0.0f, W, barra);
    Pen linea(rgb(kLinea), 1.0f);
    g.DrawLine(&linea, 0.0f, barra - 0.5f, W, barra - 0.5f);
    paintPreferences(g, W, H, barra, s, escalaDe(g_principal), v);
}

// El respaldo persiste entre dibujos. Se conserva también el hueco entre dos zonas de hover.
void pintar(HWND hwnd, HDC destino, const RECT* zona = nullptr, HRGN region = nullptr) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    const int top = stripHeight(rc.right);
    const int w = rc.right - rc.left, h = rc.bottom - top;
    if (w <= 0 || h <= 0) return;
    const int index = tabIndex(activeTab);
    if (index >= 0) {
        if (tabs[index].role != Rol::Viendo) drawWaiting(destino, w, rc.bottom, tabs[index], tabScale(w));
        drawStrip(destino, w, tabScale(w));
        return;
    }
    drawStrip(destino, w, tabScale(w));
    rc.bottom = h;
    RECT content{};
    if (zona) { content = *zona; OffsetRect(&content, 0, -top); zona = &content; }
    if (region) OffsetRgn(region, 0, -top);
    if (w <= 0 || h <= 0) return;
    RECT parte = rc;
    if (respaldo.w != w || respaldo.h != h) {
        if (!respaldo.create(destino, w, h)) return;
        region = nullptr;
    } else if (zona && !IsRectEmpty(zona)) {
        IntersectRect(&parte, zona, &rc);  // tamaño igual: el resto del búfer sigue vigente
    }
    if (IsRectEmpty(&parte)) return;
    const int guardado = SaveDC(respaldo.dc);
    IntersectClipRect(respaldo.dc, parte.left, parte.top, parte.right, parte.bottom);
    if (region) ExtSelectClipRgn(respaldo.dc, region, RGN_AND);
    homeOffset = top;
    dibujar(respaldo.dc, w, h);
    homeOffset = 0;
    RestoreDC(respaldo.dc, guardado);
    BitBlt(destino, parte.left, parte.top + top, parte.right - parte.left, parte.bottom - parte.top, respaldo.dc,
           parte.left, parte.top, SRCCOPY);
}

// Al escribir el ID solo cambia la tarjeta «Dar asistencia»: casillas, botón y aviso de abajo.
void invalidarEntrada(HWND hwnd) {
    if (entryBox.Width <= 0 || requestBox.Width <= 0) { InvalidateRect(hwnd, nullptr, FALSE); return; }
    const REAL left = std::min({entryBox.X, passwordBox.X, requestBox.X}) - 24.f;
    const REAL right = std::max({entryBox.GetRight(), passwordBox.GetRight(), requestBox.GetRight()}) + 24.f;
    const REAL top = entryBox.Y - 24.f, bottom = requestBox.GetBottom() + requestBox.Height * 1.4f;
    RECT r{static_cast<LONG>(left), static_cast<LONG>(top), static_cast<LONG>(right) + 1, static_cast<LONG>(bottom) + 1};
    RECT area{};
    GetClientRect(hwnd, &area);
    OffsetRect(&r, 0, stripHeight(area.right));
    InvalidateRect(hwnd, &r, FALSE);
}

bool copyCode(HWND hwnd, uint32_t code) {
    if (groups[3].fields[1].value || !code || !OpenClipboard(hwnd)) return false;
    bool copied = false;
    wchar_t t[16];
    swprintf(t, 16, L"%u", code);
    const size_t bytes = (wcslen(t) + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem != nullptr) {
        void* dst = GlobalLock(mem);
        if (dst != nullptr) {
            memcpy(dst, t, bytes);
            GlobalUnlock(mem);
            if (!EmptyClipboard() || !SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
            else copied = true;
        } else {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
    return copied;
}

void copiar_codigo(HWND hwnd) {
    if (copyCode(hwnd, leer_vista().codigo)) {
        copiado = true;
        SetTimer(hwnd, 1, 1600, nullptr);
        InvalidateRect(hwnd, nullptr, FALSE);
    }
}

#include "equipos.inc"

RectF hoverBox(int id) {
    if (id >= 1 && id <= 4) return menu[id - 1];
    if (page == 0) {
        const RectF boxes[] = {boton, entryBox, requestBox, recentBox, homeEye};
        if (id >= 5 && id <= 9) return boxes[id - 5];
        if (id == 18) return prechatBox;
    } else if (page == 2) {
        const RectF boxes[] = {devices.login, devices.prev, devices.next, devices.search, devices.toggle, devices.add, devices.own,
                               devices.logout};
        if (id >= 10 && id <= 17) return boxes[id - 10];
        // También cambia el borde de la tarjeta al pasar sobre cualquiera de sus acciones.
        for (const auto& row : devices.rows)
            if (id >= 20 && (id - 20) / kSlots == static_cast<int>(row.index)) return row.box;
    }
    return {};
}

template<class Invalidate>
void changeHover(int next, Invalidate invalidate) {
    if (next == hover) return;
    for (int id : {hover, next}) {
        const RectF box = hoverBox(id);
        if (box.Width > 0) invalidate(paintBounds(box));
    }
    hover = next;
}

void updateHover(HWND window, int next) {
    RECT area{};
    GetClientRect(window, &area);
    changeHover(next, [window, area](RECT r) {
        OffsetRect(&r, 0, stripHeight(area.right));
        InvalidateRect(window, &r, FALSE);
    });
}

bool swallowDeviceRelease = false;
constexpr wchar_t kInvalidPaste[] = L"El texto no es un ID válido de 9 cifras.";

bool parsePastedCode(const wchar_t* text, size_t capacity, std::wstring& result) {
    std::wstring digits;
    if (!text) return false;
    for (size_t i = 0; i < capacity; ++i) {
        const wchar_t c = text[i];
        if (!c) {
            if (checkDestination(digits, 0) != Destination::candidate) return false;
            result = digits;
            return true;
        }
        if (c == L' ' || c == L'-' || c == L'.' || c == L'\t' || c == L'\r' || c == L'\n' || c == 0xa0) continue;
        if (c < L'0' || c > L'9' || digits.size() == 9) return false;
        digits += c;
    }
    return false;
}

void pasteCode(HWND window) {
    bool ok = false;
    if (OpenClipboard(window)) {
        HANDLE data = GetClipboardData(CF_UNICODETEXT);
        const auto* text = data ? static_cast<const wchar_t*>(GlobalLock(data)) : nullptr;
        if (text) {
            ok = parsePastedCode(text, std::min<size_t>(4096, GlobalSize(data) / sizeof(wchar_t)), target);
            GlobalUnlock(data);
        }
        CloseClipboard();
    }
    editing = true;
    if (ok) feedback.clear();
    else {
        feedback = kInvalidPaste;
        SetTimer(window, kPasteError, 2600, nullptr);
    }
    InvalidateRect(window, nullptr, FALSE);
}

void togglePreferences(HWND hwnd) {
    if (settingsOpen && !confirmPreferences()) {
        InvalidateRect(hwnd, nullptr, FALSE);
        return;
    }
    settingsOpen = !settingsOpen;
    syncDevices(hwnd);
    SendMessageW(destinationPassword, EM_SETPASSWORDCHAR, L'•', 0);
    settingsMessage.clear();
    InvalidateRect(hwnd, nullptr, FALSE);
}

LRESULT CALLBACK procedimiento(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (g_msgBarraTareas && msg == g_msgBarraTareas) {
        enBandeja = tray(hwnd, NIM_ADD);
        return 0;
    }
    if (g_msgActualizado && msg == g_msgActualizado) {
        if (reiniciarSiLibre(hwnd)) return 1;
        SetTimer(hwnd, kTimerReinicio, 3000, nullptr);
        return 2;  // se reinicia al terminar la sesión
    }
    if (msg == WM_LBUTTONUP || msg == WM_MBUTTONUP || msg == WM_MOUSEMOVE || msg == WM_LBUTTONDBLCLK) {
        RECT area{};
        GetClientRect(hwnd, &area);
        const int top = stripHeight(area.right);
        const int y = static_cast<short>(HIWORD(lp));
        if (y < top || activeTab) {
            if (msg == WM_LBUTTONUP || msg == WM_MBUTTONUP)
                tabClick(area.right, static_cast<REAL>(LOWORD(lp)), static_cast<REAL>(y), msg == WM_MBUTTONUP);
            else if (hover) updateHover(hwnd, 0);
            return 0;
        }
        lp = MAKELPARAM(LOWORD(lp), y - top);
    }
    if (activeTab && msg == WM_KEYDOWN && wp == VK_F11 && !(lp & (1L << 30))) {
        auto it = views.find(activeTab);
        if (it != views.end()) it->second->alternarPantallaCompleta(it->second->g_visor);
        return 0;
    }
    if (activeTab && (msg == WM_CHAR || msg == WM_KEYDOWN || msg == WM_MOUSEWHEEL || msg == WM_CONTEXTMENU))
        return DefWindowProcW(hwnd, msg, wp, lp);
    switch (msg) {
        case WM_CTLCOLOREDIT: return editColor(wp);
        case WM_CLOSE:
            if (!saliendo && hasTechnicians()) {
                const int choice = kairosAsk(hwnd, L"Hay conexiones abiertas",
                    L"Podés dejarlas funcionando con Kairos Remote en la bandeja o cortarlas y cerrar.",
                    {L"Cancelar", L"Seguir en la bandeja", L"Cortar las conexiones"});
                const auto answer = choice == 1 ? 232 : choice == 2 ? 231 : 0;
                if (answer == 232 && enBandeja) { ShowWindow(hwnd, SW_HIDE); return 0; }
                if (answer != 231) return 0;
                for (const auto& t : tabs) terminar_sesion(t.id);
            }
            if (settingsOpen && !confirmPreferences()) {
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (profileIntegration && !installation::current() && !installation::installed() &&
                !GetPrivateProfileIntW(L"Kairos", L"skipInstall", 0, preferences.c_str()))
                showDialog(DialogMode::Install);
            if (!saliendo && enBandeja && groups[Security].fields[closeToTrayField].value) {
                ShowWindow(hwnd, SW_HIDE);
                // El aviso se muestra una sola vez por usuario.
                if (!GetPrivateProfileIntW(L"Kairos", L"trayNotice", 0, preferences.c_str()) &&
                    tray(hwnd, NIM_MODIFY, L"Este equipo puede seguir recibiendo asistencia. Para abrir o salir, "
                                           L"usá el ícono de Kairos Remote en la bandeja."))
                    WritePrivateProfileStringW(L"Kairos", L"trayNotice", L"1", preferences.c_str());
                return 0;
            }
            terminar_sesiones();
            alCambiarSesion(hwnd, 0);
            DestroyWindow(hwnd);
            return 0;
        case WM_CLIPBOARDUPDATE:
            if (!clip.writing) clip.retries = 0;
            syncClipboard(hwnd);
            return 0;
        case WM_APP_ESTADO: {
            static bool accountKnown = false;
            static std::wstring account;
            const auto current = leer_vista();
            if (!current.updateBusy) for (auto& entry : views) {
                if (!entry.second->remoteSettings.checking) continue;
                entry.second->remoteSettings.checking = false;
                kr_msg_settings reply{};
                reply.op = KR_SETTINGS_CHECKED;
                const auto result = utf8(current.updateMessage);
                strcpy_s(reply.detail, result.empty() || result.size() >= sizeof reply.detail ?
                         "No se pudo consultar el panel." : result.c_str());
                send_settings(entry.first, reply);
            }
            if (current.account != account) {
                if (accountKnown) terminar_sesiones();
                account = current.account;
            }
            if (current.estado == Estado::EnLinea) accountKnown = true;
            if (enBandeja && current.codigo != codigoBandeja) {
                codigoBandeja = current.codigo;
                tray(hwnd, NIM_MODIFY);
            }
            if (takeTrayResult(current) && enBandeja &&
                tray(hwnd, NIM_MODIFY, current.updateMessage.c_str(), L"Kairos Remote · Actualizaciones"))
                trayNoticeUntil = GetTickCount64() + 8000;  // dejar leer el globo antes de reiniciar
            if (deviceUpdate(hwnd)) InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        }
        case WM_DISPLAYCHANGE:
            displays_changed();
            return 0;
        case WM_APP_SESION:
            if (wp == 7 || wp == 8 || wp == 9) { processPrechat(wp); return 0; }
            if (wp == 10) { refreshBadges(); return 0; }
            alCambiarSesion(hwnd, wp, static_cast<uint32_t>(lp));
            return 0;
        case WM_SIZE:
            arrangeTabs();
            syncDevices(hwnd);
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_SHOWWINDOW:
            if (wp) PostMessageW(hwnd, WM_APP_SESION, 0, 0);
            if (showingDevices()) {
                if (!wp) leaveDevices(hwnd);
                else PostMessageW(hwnd, WM_APP_ESTADO, 0, 0);
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_ERASEBKGND:
            return 1;  // todo el fondo lo pinta WM_PAINT
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HRGN region = CreateRectRgn(0, 0, 0, 0);
            const bool complex = region && GetUpdateRgn(hwnd, region, FALSE) == COMPLEXREGION;
            HDC hdc = BeginPaint(hwnd, &ps);
            pintar(hwnd, hdc, &ps.rcPaint, complex ? region : nullptr);
            if (region) DeleteObject(region);
            EndPaint(hwnd, &ps);
            return 0;
        }
        case WM_PRINTCLIENT:
            pintar(hwnd, reinterpret_cast<HDC>(wp));
            return 0;
        case WM_GETMINMAXINFO: {
            auto* mm = reinterpret_cast<MINMAXINFO*>(lp);
            mm->ptMinTrackSize.x = 360;
            mm->ptMinTrackSize.y = 420;
            return 0;
        }
        case WM_DPICHANGED: {
            tabDpi = deviceDpi = LOWORD(wp) / 96.f;
            arrangeTabs();
            backdrop.reset();
            measurements.clear();
            InvalidateRect(hwnd, nullptr, FALSE);
            // Windows 10+: al pasar a un monitor con otra escala se usa el rectángulo sugerido.
            const RECT* r = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_MOUSEMOVE: {
            const int nuevo = settingsOpen ? 0 : hitTest(static_cast<REAL>(LOWORD(lp)), static_cast<REAL>(HIWORD(lp)));
            updateHover(hwnd, nuevo);
            TRACKMOUSEEVENT t = {sizeof t, TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&t);
            return 0;
        }
        case WM_MOUSELEAVE:
            updateHover(hwnd, 0);
            return 0;
        case WM_SETCURSOR:
            if (LOWORD(lp) == HTCLIENT && hover != 0) {
                SetCursor(LoadCursorW(nullptr, IDC_HAND));
                return TRUE;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_TIMER:
            if (wp == kRefreshDevices) {
                if (settingsOpen || page != 2) return 0;
                syncDevices(hwnd);
                if (devices.polling) refreshDevices();
                return 0;
            }
            if (wp == kDeviceNotice || wp == kPasteError) {
                KillTimer(hwnd, wp);
                if (wp == kDeviceNotice) devices.notice.clear();
                else if (feedback == kInvalidPaste) feedback.clear();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if (wp == 2 || wp == 3) { syncClipboard(hwnd); return 0; }
            if (wp == kTimerReinicio) { reiniciarSiLibre(hwnd); return 0; }
            KillTimer(hwnd, 1);
            copiado = false;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_CONTEXTMENU: {
            POINT point{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
            POINT client = point;
            ScreenToClient(hwnd, &client);
            RECT area{};
            GetClientRect(hwnd, &area);
            client.y -= stripHeight(area.right);
            if (page == 2 && !settingsOpen && devices.active) {
                const int hit = deviceHit(static_cast<REAL>(client.x), static_cast<REAL>(client.y));
                if (hit >= 20) {
                    const uint32_t code = devices.list[static_cast<size_t>((hit - 20) / kSlots)].code;
                    HMENU popup = CreatePopupMenu();
                    AppendMenuW(popup, MF_STRING, 1, L"Chat");
                    AppendMenuW(popup, MF_STRING, 2, L"Conectar");
                    const int choice = TrackPopupMenu(popup, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                                      point.x, point.y, 0, hwnd, nullptr);
                    DestroyMenu(popup);
                    if (choice == 1) openPrechat(code);
                    if (choice == 2) openTab(code, nullptr, 0);
                    return 0;
                }
            }
            if (!page && !settingsOpen && entryBox.Contains(static_cast<REAL>(client.x), static_cast<REAL>(client.y))) {
                SetFocus(hwnd);
                HMENU popup = CreatePopupMenu();
                if (popup) {
                    AppendMenuW(popup, MF_STRING, 1, L"Pegar\tCtrl+V");
                    const int choice = TrackPopupMenu(popup, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                                      point.x, point.y, 0, hwnd, nullptr);
                    DestroyMenu(popup);
                    if (choice == 1) pasteCode(hwnd);
                }
                return 0;
            }
            return DefWindowProcW(hwnd, msg, wp, lp);
        }
        case WM_MOUSEWHEEL:
            if (settingsOpen && selected == About) {
                POINT p{static_cast<short>(LOWORD(lp)), static_cast<short>(HIWORD(lp))};
                RECT bounds{};
                ScreenToClient(hwnd, &p);
                GetClientRect(hwnd, &bounds);
                if (scrollHistory(static_cast<REAL>(p.x), static_cast<REAL>(p.y - stripHeight(bounds.right)),
                                  GET_WHEEL_DELTA_WPARAM(wp))) InvalidateRect(hwnd, nullptr, FALSE);
            }
            if (!settingsOpen && page == 2) scrollDevices(hwnd, GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1);
            return 0;
        case WM_LBUTTONDOWN:
            swallowDeviceRelease = false;
            return DefWindowProcW(hwnd, msg, wp, lp);
        case WM_LBUTTONDBLCLK:
            if (!settingsOpen && page == 2) {
                swallowDeviceRelease = true;
                clickDevice(hwnd, static_cast<REAL>(LOWORD(lp)), static_cast<REAL>(HIWORD(lp)), true);
            }
            return 0;
        case WM_LBUTTONUP:
            if (swallowDeviceRelease) {
                swallowDeviceRelease = false;
                return 0;
            }
            SetFocus(hwnd);
            if (settingsOpen) {
                const REAL x = static_cast<REAL>(LOWORD(lp)), y = static_cast<REAL>(HIWORD(lp));
                if(backBox.Contains(x,y)) togglePreferences(hwnd);
                else if (pendingPreferences() && (applyBox.Contains(x,y) || discardBox.Contains(x,y))) {
                    focused = applyBox.Contains(x,y) ? applyFocus : discardFocus;
                    changePreference(focused);
                    InvalidateRect(hwnd, nullptr, FALSE);
                }
                else {
                    for(int i=0;i<SectionCount;++i) if(groupBox[i].Contains(x,y)) {
                        selected=i; focused=0; settingsMessage.clear();
                        history.first = 0;
                        syncDevices(hwnd);
                        InvalidateRect(hwnd,nullptr,FALSE);
                        return 0;
                    }
                    for(int i=0;i<4;++i) if(fieldBox[i].Contains(x,y)) {
                        focused=i; changePreference(i);
                    }
                    InvalidateRect(hwnd,nullptr,FALSE);
                }
                return 0;
            }
            {
                REAL x=static_cast<REAL>(LOWORD(lp)),y=static_cast<REAL>(HIWORD(lp));
                editing=false;
                for(int i=0;i<4;i++)if(menu[i].Contains(x,y)){
                    if(i==3)togglePreferences(hwnd);
                    else page=i;
                    syncDevices(hwnd);
                    InvalidateRect(hwnd,nullptr,FALSE);
                    return 0;
                }
                if (page == 2) {
                    clickDevice(hwnd, x, y, false);
                    return 0;
                }
                if(!page){
                    if(recentBox.Contains(x,y))page=1;
                    if(boton.Contains(x,y))copiar_codigo(hwnd);
                    if(entryBox.Contains(x,y))editing=true;
                    if(homeEye.Contains(x,y)) toggleEye(destinationPassword);
                    else if(passwordBox.Contains(x,y)) SetFocus(destinationPassword);
                    if(prechatBox.Contains(x,y))validateTarget(true);
                    if(requestBox.Contains(x,y))validateTarget();
                }
                InvalidateRect(hwnd,nullptr,FALSE);
            }
            return 0;
        case WM_CHAR:
            if (!settingsOpen && page == 2 && devices.active && !devices.account.empty() && !devices.unlinked) {
                if (wp == VK_BACK && !devices.query.empty()) devices.query.pop_back();
                else if (wp >= 32 && wp < 0x10000 && devices.query.size() < 64)
                    devices.query += static_cast<wchar_t>(wp);
                devices.first = 0;
                devices.rows.clear();
                InvalidateRect(hwnd, nullptr, FALSE);
                return 0;
            }
            if(!settingsOpen && !page){
                if(wp>='0' && wp<='9' && target.size()<9){
                    target+=static_cast<wchar_t>(wp);
                    feedback.clear(); editing=true;
                }
                if(wp==VK_BACK && !target.empty()){target.pop_back();feedback.clear();}
                if(wp==VK_RETURN){validateTarget();InvalidateRect(hwnd,nullptr,FALSE);}
                else invalidarEntrada(hwnd);
            }
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_F2) togglePreferences(hwnd);
            else if(settingsOpen) {
                if(wp==VK_ESCAPE)togglePreferences(hwnd);
                if(wp==VK_LEFT || wp==VK_RIGHT){
                    int position = 0;
                    while (sectionOrder[position] != selected) ++position;
                    selected = sectionOrder[(position + (wp == VK_LEFT ? SectionCount - 1 : 1)) % SectionCount];
                    history.first = 0;
                    settingsMessage.clear();
                    focused=0;
                    syncDevices(hwnd);
                }
                if(wp==VK_DOWN || wp==VK_UP || wp==VK_TAB){
                    const int count = pendingPreferences() ? discardFocus + 1 : applyFocus;
                    const bool reverse = wp == VK_UP || (wp == VK_TAB && (GetKeyState(VK_SHIFT) & 0x8000));
                    for (int i = 0; i < count; ++i) {
                        focused = (focused + (reverse ? count - 1 : 1)) % count;
                        if (focused >= applyFocus || groups[selected].fields[focused].key ||
                            (selected == Account && focused == 1 && fieldBox[1].Width > 0)) break;
                    }
                }
                if(wp==VK_RETURN || wp==VK_SPACE)changePreference(focused);
                InvalidateRect(hwnd,nullptr,FALSE);
            }
            else if (!page && ((wp == 'V' && (GetKeyState(VK_CONTROL) & 0x8000)) ||
                               (wp == VK_INSERT && (GetKeyState(VK_SHIFT) & 0x8000)))) pasteCode(hwnd);
            else if (page == 2 && (wp == VK_NEXT || wp == VK_PRIOR)) scrollDevices(hwnd, wp == VK_NEXT ? 1 : -1);
            else if (page == 2 && wp == VK_ESCAPE && !devices.query.empty()) {
                devices.query.clear();
                scrollDevices(hwnd, -500);
            }
            else if (page == 2 && wp == VK_ESCAPE) {
                leaveDevices(hwnd);
                page = 0;
                InvalidateRect(hwnd, nullptr, FALSE);
            }
            else if(wp==VK_TAB && !page) SetFocus(destinationPassword);
            else if(wp==VK_ESCAPE){ SendMessageW(destinationPassword, EM_SETPASSWORDCHAR, L'•', 0); SetWindowTextW(destinationPassword, L""); page=0; target.clear(); feedback.clear(); editing=false; InvalidateRect(hwnd,nullptr,FALSE); }
            else if (wp == 'C' && (GetKeyState(VK_CONTROL) & 0x8000) != 0) copiar_codigo(hwnd);
            return 0;
        case kTray:
            if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK) {
                if (IsIconic(hwnd) || !IsWindowVisible(hwnd)) ShowWindow(hwnd, SW_SHOWMAXIMIZED);
                SetForegroundWindow(hwnd);
            } else if (lp == WM_RBUTTONUP || lp == WM_CONTEXTMENU) {
                HMENU menuBandeja = CreatePopupMenu();
                if (!menuBandeja) return 0;
                AppendMenuW(menuBandeja, MF_STRING, kMenuAbrir, L"Abrir Kairos Remote");
                const bool puedeCopiar = leer_vista().codigo && !groups[Privacy].fields[1].value;
                AppendMenuW(menuBandeja, MF_STRING | (puedeCopiar ? 0 : MF_GRAYED), kMenuCopiar, L"Copiar mi ID");
                AppendMenuW(menuBandeja, MF_STRING | (leer_vista().updateBusy || trayUpdate ? MF_GRAYED : 0),
                            kMenuActualizar, L"Buscar actualizaciones");
                AppendMenuW(menuBandeja, MF_SEPARATOR, 0, nullptr);
                AppendMenuW(menuBandeja, MF_STRING, kMenuSalir, L"Salir");
                SetMenuDefaultItem(menuBandeja, kMenuAbrir, FALSE);
                POINT p{};
                GetCursorPos(&p);
                SetForegroundWindow(hwnd);  // sin esto el menú no se cierra al hacer clic afuera
                const UINT elegido = TrackPopupMenu(menuBandeja, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON,
                                                    p.x, p.y, 0, hwnd, nullptr);
                DestroyMenu(menuBandeja);
                PostMessageW(hwnd, WM_NULL, 0, 0);
                if (elegido == kMenuAbrir) {
                    ShowWindow(hwnd, SW_SHOWMAXIMIZED);
                    SetForegroundWindow(hwnd);
                } else if (elegido == kMenuCopiar) {
                    copyCode(hwnd, leer_vista().codigo);
                } else if (elegido == kMenuActualizar) {
                    trayUpdate = check_update(true);
                    if (!trayUpdate)
                        tray(hwnd, NIM_MODIFY, leer_vista().updateBusy ? L"Ya hay una búsqueda en curso." :
                             L"Se necesita una conexión segura con el panel.", L"Kairos Remote · Actualizaciones");
                } else if (elegido == kMenuSalir) {
                    if (leer_sesion().rol != Rol::Ninguno &&
                        kairosAsk(hwnd, L"Salir de Kairos Remote", L"Si salís, se cortan todas las conexiones de asistencia.",
                                  {L"Cancelar", L"Salir igual"}, true) != 1) return 0;
                    saliendo = true;
                    PostMessageW(hwnd, WM_CLOSE, 0, 0);
                }
            }
            return 0;
        case WM_DESTROY:
            for (auto& item : prechats) item.second->destroy();
            prechats.clear();
            decoration.reset();
            plainHeader.reset();
            respaldo.reset();
            backdrop.reset();
            fonts.clear();
            measurements.clear();
            for (auto& row : formats) for (auto& format : row) format.reset();
            leaveDevices(hwnd);
            if (enBandeja) tray(hwnd, NIM_DELETE);
            enBandeja = false;
            watchClipboard(hwnd, EstadoSesion{});
            terminar_sesiones();
            localBar.update({});
            requestNotice.update({});
            for (auto& entry : views) entry.second->closeWindows();
            views.clear();
            PostQuitMessage(0);
            return 0;
        default:
            return DefWindowProcW(hwnd, msg, wp, lp);
    }
}

bool leer_texto(const std::wstring& ruta, std::string* out) {
    HANDLE h = CreateFileW(ruta.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER size = {};
    bool ok = GetFileSizeEx(h, &size) && size.QuadPart > 0 && size.QuadPart < 1024 * 1024;
    if (ok) {
        out->resize(static_cast<size_t>(size.QuadPart));
        DWORD n = 0;
        ok = ReadFile(h, &(*out)[0], static_cast<DWORD>(out->size()), &n, nullptr) && n == out->size();
    }
    CloseHandle(h);
    return ok;
}

void error_y_salir(const std::wstring& mensaje) {
    MessageBoxW(nullptr, mensaje.c_str(), L"Kairos Remote", MB_ICONERROR | MB_OK);
}

// Lee la línea de comandos. false si es inválida (ya se mostró el error).
bool configurar(Configuracion* c) {
    c->url_texto = kPanelProduccion;
    c->ca_pem = kRaicesPanel;
    c->carpeta = carpeta_datos_predeterminada();
    std::wstring ca_prueba, relay_texto;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv == nullptr) return false;
    bool ok = true;
    for (int i = 1; i < argc && ok; ++i) {
        const std::wstring a = argv[i];
        const bool hay_valor = i + 1 < argc;
        if (a == L"/segundo-plano") { background = true; continue; }
        if (a == L"/desinstalar" && argc == 2) { uninstallRequested = true; continue; }
        standardLaunch = false;
        if (a == L"--demo-local") {
            prueba = true;
        } else if (a == L"--panel" && hay_valor) {
            c->url_texto = argv[++i];
        } else if (a == L"--relay" && hay_valor) {
            relay_texto = argv[++i];
        } else if (a == L"--ca-prueba" && hay_valor) {
            ca_prueba = argv[++i];
        } else if (a == L"--clave-alta" && hay_valor) {
            c->clave_alta = utf8(argv[++i]);
        } else if (a == L"--datos" && hay_valor) {
            c->carpeta = argv[++i];
        } else {
            error_y_salir(L"Opción desconocida o sin valor: " + a);
            ok = false;
        }
    }
    LocalFree(argv);
    if (!ok) return false;

    std::wstring error;
    if (!parse_panel_url(c->url_texto, &c->url, &error)) {
        error_y_salir(error);
        return false;
    }
    prueba = prueba && c->url.loopback;
    g_sesiones.url = relay_del_panel(c->url);
    if (!relay_texto.empty() && !parse_relay_url(relay_texto, &g_sesiones.url, &error)) {
        error_y_salir(error);
        return false;
    }
    if (!ca_prueba.empty()) {
        // Reemplazar las raíces solo tiene sentido contra un panel y un relay de pruebas en este equipo.
        if (!c->url.loopback || !g_sesiones.url.loopback || !leer_texto(ca_prueba, &c->ca_pem)) {
            error_y_salir(L"--ca-prueba solo se acepta con panel y relay locales y un archivo PEM legible.");
            return false;
        }
    }
    g_sesiones.ca_pem = c->ca_pem;
    if (c->carpeta.empty()) {
        error_y_salir(L"No se encontró la carpeta de datos del usuario.");
        return false;
    }
    g_sesiones.carpeta = c->carpeta;
    return true;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instancia, HINSTANCE, LPWSTR, int) {
    // No abrir diálogos del sistema al consultar una unidad extraíble sin medio (también en Vista).
    SetErrorMode(GetErrorMode() | SEM_FAILCRITICALERRORS);
    // El manifiesto ya declara el DPI; esto cubre a Vista/7 si no interpretan su valor.
    if (!IsProcessDPIAware()) SetProcessDPIAware();
    if (!configurar(&g_config)) return 2;

    profileIntegration = g_config.carpeta == carpeta_datos_predeterminada() && standardLaunch;
    if (uninstallRequested) {
        if (!installation::current()) return 2;
        if (MessageBoxW(nullptr, L"¿Desinstalar Kairos Remote? Se conservará la identidad de este usuario.",
                        L"Kairos Remote", MB_YESNO | MB_DEFBUTTON2) != IDYES) return 0;
        HANDLE active = OpenMutexW(SYNCHRONIZE, FALSE, installation::mutex_name().c_str());
        if (active) {
            CloseHandle(active);
            error_y_salir(L"Cerrá Kairos Remote antes de desinstalarlo.");
            return 2;
        }
        if (installation::uninstall()) return 0;
        error_y_salir(L"No se pudo completar la desinstalación.");
        return 2;
    }
    g_msgActualizado = RegisterWindowMessageW(installation::kUpdatedMessage);
    if (profileIntegration && installation::current()) installation::cleanup();
    // Entrada 042: un .exe más nuevo que la copia instalada la actualiza (antes abría la vieja).
    if (profileIntegration && !background && installation::outdated()) {
        const std::wstring vieja = versionCorta(installation::installed_version());
        const std::wstring nueva = versionCorta(installation::running_version());
        const std::wstring pregunta = L"Este equipo tiene instalada la versión " + vieja +
            L" de Kairos Remote.\n\n¿Actualizarla a la " + nueva + L"?\n\n"
            L"Si hay una sesión en curso, sigue sin cortarse y Kairos Remote se reinicia solo al terminar.";
        if (MessageBoxW(nullptr, pregunta.c_str(), L"Kairos Remote", MB_YESNO | MB_ICONQUESTION) == IDYES) {
            if (installation::install()) {
                HWND otra = FindWindowW(kClase, nullptr);
                DWORD_PTR respuesta = 0;
                if (otra && SendMessageTimeoutW(otra, g_msgActualizado, 0, 0, SMTO_ABORTIFHUNG, 5000, &respuesta) &&
                    respuesta == 2) {
                    MessageBoxW(nullptr, (L"Kairos Remote " + nueva + L" quedó instalado. La sesión en curso "
                                          L"sigue y la aplicación se reinicia al terminarla.").c_str(),
                                L"Kairos Remote", MB_OK | MB_ICONINFORMATION);
                    return 0;
                }
                if (otra && respuesta == 1) return 0;  // la abierta se reinicia sola en la versión nueva
                if (otra) {
                    // Una versión anterior a la 0.5.0 no conoce el aviso: hay que cerrarla.
                    if (MessageBoxW(nullptr, (L"Kairos Remote " + nueva + L" quedó instalado, pero la versión " + vieja +
                                              L" sigue abierta.\n\n¿Cerrarla ahora y abrir la nueva?\n\nSi alguien está "
                                              L"conectado a este equipo, la sesión se corta: puede volver a conectarse "
                                              L"en unos segundos con el mismo ID.").c_str(),
                                    L"Kairos Remote", MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
                    HANDLE abierta = OpenMutexW(SYNCHRONIZE, FALSE, installation::mutex_name().c_str());
                    PostMessageW(otra, WM_CLOSE, 0, 0);
                    if (abierta) {
                        const DWORD espera = WaitForSingleObject(abierta, 15000);
                        if (espera == WAIT_OBJECT_0 || espera == WAIT_ABANDONED) ReleaseMutex(abierta);
                        CloseHandle(abierta);
                    }
                }
                if (installation::launch()) return 0;
            }
            error_y_salir(L"No se pudo actualizar la copia instalada. Cerrá Kairos Remote y volvé a intentarlo.");
            return 2;
        }
    }
    if (profileIntegration && !installation::current() && installation::installed() && !background &&
        !installation::outdated() && installation::launch()) return 0;

    // Una sola ventana por usuario con la carpeta de datos habitual.
    HANDLE unica = nullptr;
    if (g_config.carpeta == carpeta_datos_predeterminada()) {
        unica = CreateMutexW(nullptr, TRUE, installation::mutex_name().c_str());
        if (!unica) { error_y_salir(L"No se pudo comprobar la instancia de este usuario."); return 2; }
        if (unica != nullptr && GetLastError() == ERROR_ALREADY_EXISTS) {
            HWND otra = nullptr;
            for (unsigned i = 0; !otra && i < 40; ++i) {
                otra = FindWindowW(kClase, nullptr);
                if (!otra) Sleep(50);
            }
            if (otra != nullptr) {
                ShowWindow(otra, SW_SHOWMAXIMIZED);
                SetForegroundWindow(otra);
            }
            CloseHandle(unica);
            return 0;
        }
    }

    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
        error_y_salir(L"No se pudo iniciar la red de Windows.");
        return 3;
    }
    GdiplusStartupInput entrada;
    ULONG_PTR gdiplus = 0;
    if (GdiplusStartup(&gdiplus, &entrada, nullptr) != Ok) {
        error_y_salir(L"No se pudo iniciar GDI+.");
        return 3;
    }

    loadPreferences();
    settingsOpen = groups[0].fields[0].value != 0;
    cargar_logo(instancia);
    cargar_icono(instancia);
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof wc;
    wc.style = CS_DBLCLKS;
    wc.lpfnWndProc = procedimiento;
    wc.hInstance = instancia;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(instancia, MAKEINTRESOURCEW(1));
    wc.lpszClassName = kClase;
    RegisterClassExW(&wc);
    registrarVentanasSesion(instancia);

    HWND hwnd = CreateWindowExW(0, kClase, L"Kairos Remote", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT,
                                1100, 720, nullptr, nullptr, instancia, nullptr);
    if (hwnd == nullptr) {
        error_y_salir(L"No se pudo crear la ventana.");
        return 3;
    }
    g_principal = hwnd;
    destinationPassword = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | WS_TABSTOP | ES_PASSWORD | ES_AUTOHSCROLL,
                                          0, 0, 0, 0, hwnd, nullptr, instancia, nullptr);
    if (!destinationPassword) { error_y_salir(L"No se pudo crear el campo de contraseña."); return 3; }
    SendMessageW(destinationPassword, EM_SETPASSWORDCHAR, L'•', 0);
    SendMessageW(destinationPassword, EM_SETLIMITTEXT, 129, 0);
    oldEdit = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(destinationPassword, GWLP_WNDPROC,
                                                         reinterpret_cast<LONG_PTR>(homeEditProc)));
    g_msgBarraTareas = RegisterWindowMessageW(L"TaskbarCreated");
    enBandeja = tray(hwnd, NIM_ADD);
    if (!background || !enBandeja) ShowWindow(hwnd, SW_SHOWMAXIMIZED);
    UpdateWindow(hwnd);

    if (!iniciar_trabajador(g_config, hwnd, WM_APP_ESTADO)) error_y_salir(L"No se pudo iniciar la conexión.");
    if (!iniciar_sesiones(g_sesiones, hwnd, WM_APP_SESION)) error_y_salir(L"No se pudo iniciar el servicio de sesiones.");

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        if (m.message == WM_KEYDOWN && (m.hwnd == hwnd || IsChild(hwnd, m.hwnd))) {
            const auto it = views.find(activeTab);
            const bool inViewer = it != views.end() && m.hwnd == it->second->g_visor;
            if (tabShortcut(m.wParam, GetKeyState(VK_CONTROL) < 0, GetKeyState(VK_SHIFT) < 0, inViewer)) continue;
        }
        bool handled = false;
        for (const auto& entry : views) {
            auto ui = entry.second;
            if ((ui->chat.window && IsDialogMessageW(ui->chat.window, &m)) ||
                (ui->progressWindow && IsDialogMessageW(ui->progressWindow, &m))) { handled = true; break; }
        }
        if (handled) continue;
        if (m.hwnd == destinationPassword && m.message == WM_KEYDOWN &&
            (m.wParam == VK_RETURN || m.wParam == VK_TAB || m.wParam == VK_ESCAPE || m.wParam == VK_F2)) {
            SetFocus(hwnd);
            if (m.wParam == VK_RETURN) validateTarget();
            if (m.wParam == VK_ESCAPE || m.wParam == VK_F2) SendMessageW(hwnd, WM_KEYDOWN, m.wParam, m.lParam);
            InvalidateRect(hwnd, nullptr, FALSE);
            continue;
        }
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }

    set_auto_update(false);  // el trabajador ya no consultará la colección de sesiones
    detener_sesiones(2000);
    detener_trabajador(3000);
    if (homeFont) DeleteObject(homeFont);
    delete logo;
    delete icono;
    if (datosIcono) datosIcono->Release();
    if (datosLogo) datosLogo->Release();
    GdiplusShutdown(gdiplus);
    WSACleanup();
    if (unica != nullptr) CloseHandle(unica);
    // Después de soltar el mutex, para que la versión nueva no encuentre esta instancia.
    if (relanzar) installation::launch_with(relanzarVisible ? nullptr : L"/segundo-plano");
    return static_cast<int>(m.wParam);
}
