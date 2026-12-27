// Kairos Remote para Windows (Vista SP2 a 11, x86 y x64): ventana principal.
//
// Muestra el ID del equipo y el estado de conexión con el panel, maximizada y adaptada a
// cualquier tamaño y DPI (diseño 4, ver Diseno/GUIA-INTERFAZ.md). El alta y la señal
// corren en trabajador.cpp. Opciones de línea de comandos (pruebas y soporte):
//   --panel URL         panel distinto del de producción (http:// solo hacia este equipo)
//   --ca-prueba ARCHIVO raíces PEM de prueba; solo se aceptan junto con un panel local
//   --clave-alta CLAVE  cabecera X-Kairos-Alta, si el panel la exige
//   --datos CARPETA     carpeta de datos distinta (pruebas)
#include "identidad.h"
#include "inventario.h"
#include "raices_panel.h"
#include "trabajador.h"

#include <windows.h>
#include <objidl.h>
#include <shellapi.h>

#include <algorithm>
namespace Gdiplus {
using std::max;
using std::min;
}  // namespace Gdiplus
#pragma warning(push, 3)
#include <gdiplus.h>
#pragma warning(pop)

#include <cstdio>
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

Configuracion g_config;
RectF boton, demo;
bool prueba = false;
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

// ---- Paleta del diseño 4 ------------------------------------------------------------

Color rgb(uint32_t v, BYTE a = 255) {
    return Color(a, static_cast<BYTE>(v >> 16), static_cast<BYTE>(v >> 8), static_cast<BYTE>(v));
}
const uint32_t kFondo = 0x060f20, kFondoLuz = 0x102947, kBarra = 0x081326, kLinea = 0x213853, kTarjeta = 0x0c1b30,
               kTexto = 0xf4f9ff, kTenue = 0xa5bad4, kAcento = 0x51e4fa;

struct Chip {
    const wchar_t* texto;
    uint32_t fondo, borde, letra, punto;
};

struct Presentacion {
    Chip chip;
    std::wstring detalle;
};

Presentacion presentar(const Vista& v) {
    const Chip verde = {L"En línea", 0x0b282e, 0x245050, 0x69e7c3, 0x52efb2};
    const Chip cian = {L"Conectando", 0x0b2236, 0x244a66, 0x8fdcf0, 0x51e4fa};
    const Chip ambar = {L"Sin conexión", 0x2a220c, 0x50451f, 0xf3c969, 0xf3c969};
    const Chip rojo = {L"", 0x2e0f14, 0x5a2430, 0xff9aa8, 0xff6b81};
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
            p.detalle = prueba ? L"Registro local activo. La asistencia remota aún no está habilitada."
                               : L"Registrado en el panel de soporte. Compartí este ID con tu técnico.";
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

// Tamaño en píxeles que entra en el ancho dado (achica la letra si hace falta).
REAL ajustar(Graphics& g, const std::wstring& texto, const wchar_t* familia, INT estilo, REAL tam, REAL ancho) {
    for (int i = 0; i < 12; ++i) {
        Font f(familia, tam, estilo, UnitPixel);
        RectF caja;
        g.MeasureString(texto.c_str(), -1, &f, PointF(0, 0), &caja);
        if (caja.Width <= ancho) break;
        tam *= 0.9f;
    }
    return tam;
}

void texto(Graphics& g, const std::wstring& t, const wchar_t* familia, INT estilo, REAL tam, uint32_t color,
           const RectF& caja, StringAlignment horizontal) {
    Font f(familia, tam, estilo, UnitPixel);
    SolidBrush b(rgb(color));
    StringFormat fmt;
    fmt.SetAlignment(horizontal);
    fmt.SetLineAlignment(StringAlignmentCenter);
    fmt.SetTrimming(StringTrimmingEllipsisCharacter);
    g.DrawString(t.c_str(), -1, &f, caja, &fmt, &b);
}

#include "preferences.inc"

void dibujar(HDC hdc, int ancho, int alto) {
    if (ancho <= 0 || alto <= 0) return;
    const Vista v = leer_vista();
    const Presentacion p = presentar(v);
    const REAL W = static_cast<REAL>(ancho), H = static_cast<REAL>(alto);
    // Escala respecto del diseño de referencia de 1366 x 768; acotada para pantallas extremas.
    const REAL s = std::max(0.5f, std::min(2.8f, std::min(W / 1366.0f, H / 768.0f) * 1.15f));
    const wchar_t* fuente = L"Segoe UI";

    Graphics g(hdc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);

    // Fondo con el brillo azul arriba a la derecha.
    SolidBrush fondo(rgb(kFondo));
    g.FillRectangle(&fondo, 0.0f, 0.0f, W, H);
    if (!groups[1].fields[2].value) {
        GraphicsPath luz;
        luz.AddEllipse(W * 0.74f - W * 0.6f, -H * 0.6f, W * 1.2f, H * 1.2f);
        PathGradientBrush brillo(&luz);
        brillo.SetCenterColor(rgb(kFondoLuz));
        Color borde = rgb(kFondo, 0);
        INT n = 1;
        brillo.SetSurroundColors(&borde, &n);
        g.FillPath(&brillo, &luz);
    }

    // Barra superior: marca y estado.
    const REAL barra = std::max(52.0f, 76.0f * s);
    const REAL margen = std::max(16.0f, 32.0f * s);
    SolidBrush bBarra(rgb(kBarra));
    g.FillRectangle(&bBarra, 0.0f, 0.0f, W, barra);
    Pen linea(rgb(kLinea), 1.0f);
    g.DrawLine(&linea, 0.0f, barra - 0.5f, W, barra - 0.5f);

    if (settingsOpen) { paintPreferences(g,W,H,barra,s); return; }
    if (logo && logo->GetLastStatus() == Ok) {
        const REAL wLogo = std::min(W * 0.4f, barra * 2.7f);
        const REAL hLogo = wLogo * 240.0f / 984.0f;
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.DrawImage(logo, RectF(margen, (barra - hLogo) / 2, wLogo, hLogo));
    } else {
        const REAL tamMarca = std::max(15.0f, 22.0f * s);
        // Formato tipográfico: sin el margen extra de GDI+, el espacio entre palabras no
        // depende del tamaño de la ventana.
        Font f(fuente, tamMarca, FontStyleBold, UnitPixel);
        StringFormat fmt(StringFormat::GenericTypographic());
        RectF caja;
        g.MeasureString(L"KAIROS", -1, &f, PointF(0, 0), &fmt, &caja);
        const REAL y = (barra - caja.Height) / 2;
        SolidBrush blanco(rgb(kTexto)), cian(rgb(accent()));
        g.DrawString(L"KAIROS", -1, &f, PointF(margen, y), &fmt, &blanco);
        g.DrawString(L"REMOTE", -1, &f, PointF(margen + caja.Width + tamMarca * 0.28f, y), &fmt, &cian);
    }

    // Chip de estado a la derecha de la barra.
    {
        const REAL tam = std::max(11.0f, 13.0f * s);
        Font f(fuente, tam, FontStyleBold, UnitPixel);
        RectF medida;
        g.MeasureString(p.chip.texto, -1, &f, PointF(0, 0), &medida);
        const REAL punto = tam * 0.55f, relleno = tam * 1.1f;
        const REAL cw = medida.Width + punto + relleno * 2.2f, ch = tam * 2.3f;
        const REAL cx = W - margen - cw, cy = (barra - ch) / 2;
        GraphicsPath chip;
        redondeado(chip, cx, cy, cw, ch, ch / 2);
        SolidBrush bf(rgb(p.chip.fondo));
        Pen pb(rgb(p.chip.borde), 1.0f);
        g.FillPath(&bf, &chip);
        g.DrawPath(&pb, &chip);
        SolidBrush halo(rgb(p.chip.punto, 70));
        SolidBrush bp(rgb(p.chip.punto));
        const REAL px = cx + relleno, py = cy + ch / 2 - punto / 2;
        g.FillEllipse(&halo, px - punto * 0.6f, py - punto * 0.6f, punto * 2.2f, punto * 2.2f);
        g.FillEllipse(&bp, px, py, punto, punto);
        texto(g, p.chip.texto, fuente, FontStyleBold, tam, p.chip.letra,
              RectF(px + punto + relleno * 0.6f, cy, cw, ch), StringAlignmentNear);
    }

    // Tarjeta central con el ID. Su alto sale del contenido medido (el texto de estado puede
    // ocupar varias líneas en pantallas angostas), centrada en el espacio libre.
    const REAL pie = std::max(28.0f, 40.0f * s);
    const REAL libreAlto = H - barra - pie;
    const REAL tw = std::min(W - margen * 2, 820.0f * s);
    const REAL relleno = std::max(16.0f, 30.0f * s);
    const REAL interior = tw - relleno * 2;
    const REAL tamEtiqueta = std::max(11.0f, 15.0f * s);
    const REAL tamDetalle = std::max(12.0f, 16.0f * s);
    const REAL tamAyuda = std::max(10.0f, 12.5f * s);
    const std::wstring codigo = v.codigo && groups[3].fields[0].value ? L"••• ••• •••" : formatear_codigo(v.codigo);
    const REAL tamCodigo = ajustar(g, codigo, fuente, FontStyleBold, std::max(30.0f, (groups[1].fields[1].value == 1 ? 100.0f : groups[1].fields[1].value == 2 ? 64.0f : 84.0f) * s), interior);
    REAL altoDetalle = tamDetalle * 1.5f;
    {
        Font f(fuente, tamDetalle, FontStyleRegular, UnitPixel);
        StringFormat fmt;
        fmt.SetAlignment(StringAlignmentCenter);
        RectF medida;
        g.MeasureString(p.detalle.c_str(), -1, &f, RectF(0, 0, interior, 10000.0f), &fmt, &medida);
        altoDetalle = std::max(altoDetalle, medida.Height + tamDetalle * 0.3f);
    }
    const REAL altoEtiqueta = tamEtiqueta * 1.8f, altoCodigo = tamCodigo * 1.3f;
    const REAL altoAcento = std::max(2.0f, 3.0f * s), aire = std::max(10.0f, 18.0f * s);
    boton = RectF();
    demo = RectF();
    const REAL altoAyuda = tamAyuda * 3.2f + aire;
    const REAL th = std::min(libreAlto - 16.0f,
                             relleno + altoEtiqueta + altoCodigo + aire + altoAcento + aire + altoDetalle + altoAyuda +
                                 relleno);
    const REAL tx = (W - tw) / 2, ty = barra + (libreAlto - th) / 2;
    if (th > 60.0f) {
        GraphicsPath tarjeta;
        redondeado(tarjeta, tx, ty, tw, th, 20.0f * s);
        SolidBrush bt(rgb(kTarjeta, 235));
        Pen pt(rgb(kLinea), 1.0f);
        g.FillPath(&bt, &tarjeta);
        g.DrawPath(&pt, &tarjeta);

        const REAL ix = tx + relleno;
        REAL y = ty + relleno;
        texto(g, v.codigo != 0 ? L"ID DE ESTE EQUIPO" : L"OBTENIENDO EL ID DE ESTE EQUIPO", fuente, FontStyleBold,
              tamEtiqueta, kTenue, RectF(ix, y, interior, altoEtiqueta), StringAlignmentCenter);
        y += altoEtiqueta;
        texto(g, codigo, fuente, FontStyleBold, tamCodigo, v.codigo != 0 ? kTexto : kTenue,
              RectF(ix, y, interior, altoCodigo), StringAlignmentCenter);
        y += altoCodigo + aire;

        // Subrayado de acento bajo el número.
        SolidBrush acento(rgb(accent()));
        const REAL ancho_acento = std::min(interior * 0.3f, 160.0f * s);
        g.FillRectangle(&acento, tx + (tw - ancho_acento) / 2, y, ancho_acento, altoAcento);
        y += altoAcento + aire;

        texto(g, p.detalle, fuente, FontStyleRegular, tamDetalle, kTexto, RectF(ix, y, interior, altoDetalle),
              StringAlignmentCenter);
        y += altoDetalle;
        {
            const REAL bw = std::min((interior - aire) / 2, tamAyuda * 16);
            boton = RectF((W - (2 * bw + aire)) / 2, y + aire, bw, altoAyuda - aire);
            GraphicsPath forma;
            redondeado(forma, boton.X, boton.Y, boton.Width, boton.Height, tamAyuda * 0.75f);
            LinearGradientBrush tinta(boton, rgb(copiado ? 0x69e7c3 : accent()), rgb(0x48baff), 0.0f);
            g.FillPath(&tinta, &forma);
            texto(g, !v.codigo || groups[3].fields[1].value ? L"Copia inactiva" : copiado ? L"ID copiado" : L"Copiar ID   ·   Ctrl+C", fuente, FontStyleBold,
                  tamAyuda, kFondo, boton, StringAlignmentCenter);
            {
                demo = RectF(boton.X + bw + aire, boton.Y, bw, boton.Height);
                GraphicsPath marco;
                redondeado(marco, demo.X, demo.Y, bw, demo.Height, tamAyuda * 0.75f);
                Pen borde(rgb(accent()), 1.0f);
                g.DrawPath(&borde, &marco);
                texto(g, L"Ajustes  ·  F2", fuente, FontStyleBold, tamAyuda, accent(), demo, StringAlignmentCenter);
            }
        }
    }

    // Pie: panel y versión.
    std::wstring pieTexto = L"Panel: ";
    pieTexto += g_config.url_texto + L"     ·     Kairos Remote ";
    const char* ver = kr_version();
    while (*ver) pieTexto += static_cast<wchar_t>(*ver++);
    texto(g, pieTexto, fuente, FontStyleRegular, std::max(10.0f, 12.0f * s), kTenue,
          RectF(margen, H - pie, W - margen * 2, pie), StringAlignmentCenter);
}

// Doble búfer: se dibuja en memoria y se copia de una vez (sin parpadeo).
void pintar(HWND hwnd, HDC destino) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    const int w = rc.right - rc.left, h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0) return;
    HDC memoria = CreateCompatibleDC(destino);
    HBITMAP bmp = CreateCompatibleBitmap(destino, w, h);
    HGDIOBJ anterior = SelectObject(memoria, bmp);
    dibujar(memoria, w, h);
    BitBlt(destino, 0, 0, w, h, memoria, 0, 0, SRCCOPY);
    SelectObject(memoria, anterior);
    DeleteObject(bmp);
    DeleteDC(memoria);
}

void copiar_codigo(HWND hwnd) {
    const Vista v = leer_vista();
    if (groups[3].fields[1].value || v.codigo == 0 || !OpenClipboard(hwnd)) return;
    EmptyClipboard();
    wchar_t t[16];
    swprintf(t, 16, L"%u", v.codigo);
    const size_t bytes = (wcslen(t) + 1) * sizeof(wchar_t);
    HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (mem != nullptr) {
        void* dst = GlobalLock(mem);
        if (dst != nullptr) {
            memcpy(dst, t, bytes);
            GlobalUnlock(mem);
            if (SetClipboardData(CF_UNICODETEXT, mem) == nullptr) GlobalFree(mem);
            else {
                copiado = true;
                SetTimer(hwnd, 1, 1600, nullptr);
                InvalidateRect(hwnd, nullptr, FALSE);
            }
        } else {
            GlobalFree(mem);
        }
    }
    CloseClipboard();
}

void togglePreferences(HWND hwnd) {
    settingsOpen = !settingsOpen;
    InvalidateRect(hwnd, nullptr, FALSE);
}

LRESULT CALLBACK procedimiento(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
        case WM_APP_ESTADO:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_SIZE:
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_ERASEBKGND:
            return 1;  // todo el fondo lo pinta WM_PAINT
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            pintar(hwnd, hdc);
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
            // Windows 10+: al pasar a un monitor con otra escala se usa el rectángulo sugerido.
            const RECT* r = reinterpret_cast<const RECT*>(lp);
            SetWindowPos(hwnd, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                         SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        case WM_TIMER:
            KillTimer(hwnd, 1);
            copiado = false;
            InvalidateRect(hwnd, nullptr, FALSE);
            return 0;
        case WM_LBUTTONUP:
            if (settingsOpen) {
                const REAL x = static_cast<REAL>(LOWORD(lp)), y = static_cast<REAL>(HIWORD(lp));
                if(backBox.Contains(x,y)) togglePreferences(hwnd);
                else {
                    for(int i=0;i<10;++i) if(groupBox[i].Contains(x,y)) {
                        selected=i; focused=0;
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
            if (demo.Contains(static_cast<REAL>(LOWORD(lp)), static_cast<REAL>(HIWORD(lp)))) togglePreferences(hwnd);
            if (boton.Contains(static_cast<REAL>(LOWORD(lp)), static_cast<REAL>(HIWORD(lp)))) copiar_codigo(hwnd);
            return 0;
        case WM_KEYDOWN:
            if (wp == VK_F2) togglePreferences(hwnd);
            else if(settingsOpen) {
                if(wp==VK_ESCAPE)togglePreferences(hwnd);
                if(wp==VK_LEFT || wp==VK_RIGHT){
                    selected=(selected+(wp==VK_LEFT?9:1))%10;
                    focused=0;
                }
                if(wp==VK_DOWN || wp==VK_UP || wp==VK_TAB){
                    for(int i=0;i<4;++i){
                        focused=(focused+(wp==VK_UP?3:1))%4;
                        if(groups[selected].fields[focused].key) break;
                    }
                }
                if(wp==VK_RETURN || wp==VK_SPACE)changePreference(focused);
                InvalidateRect(hwnd,nullptr,FALSE);
            }
            else if (wp == 'C' && (GetKeyState(VK_CONTROL) & 0x8000) != 0) copiar_codigo(hwnd);
            return 0;
        case WM_DESTROY:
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
    std::wstring ca_prueba;
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv == nullptr) return false;
    bool ok = true;
    for (int i = 1; i < argc && ok; ++i) {
        const std::wstring a = argv[i];
        const bool hay_valor = i + 1 < argc;
        if (a == L"--demo-local") {
            prueba = true;
        } else if (a == L"--panel" && hay_valor) {
            c->url_texto = argv[++i];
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
    if (!ca_prueba.empty()) {
        // Reemplazar las raíces solo tiene sentido contra un panel de pruebas en este equipo.
        if (!c->url.loopback || !leer_texto(ca_prueba, &c->ca_pem)) {
            error_y_salir(L"--ca-prueba solo se acepta con un panel local y un archivo PEM legible.");
            return false;
        }
    }
    if (c->carpeta.empty()) {
        error_y_salir(L"No se encontró la carpeta de datos del usuario.");
        return false;
    }
    return true;
}

}  // namespace

int WINAPI wWinMain(HINSTANCE instancia, HINSTANCE, LPWSTR, int) {
    // El manifiesto ya declara el DPI; esto cubre a Vista/7 si no interpretan su valor.
    if (!IsProcessDPIAware()) SetProcessDPIAware();
    if (!configurar(&g_config)) return 2;

    // Una sola ventana por usuario con la carpeta de datos habitual.
    HANDLE unica = nullptr;
    if (g_config.carpeta == carpeta_datos_predeterminada()) {
        unica = CreateMutexW(nullptr, TRUE, L"Local\\KairosRemote.Principal");
        if (unica != nullptr && GetLastError() == ERROR_ALREADY_EXISTS) {
            HWND otra = FindWindowW(kClase, nullptr);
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
    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof wc;
    wc.lpfnWndProc = procedimiento;
    wc.hInstance = instancia;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = LoadIconW(instancia, MAKEINTRESOURCEW(1));
    wc.lpszClassName = kClase;
    RegisterClassExW(&wc);

    HWND hwnd = CreateWindowExW(0, kClase, L"Kairos Remote", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                1100, 720, nullptr, nullptr, instancia, nullptr);
    if (hwnd == nullptr) {
        error_y_salir(L"No se pudo crear la ventana.");
        return 3;
    }
    ShowWindow(hwnd, SW_SHOWMAXIMIZED);  // requisito: ocupa toda la pantalla
    UpdateWindow(hwnd);

    if (!iniciar_trabajador(g_config, hwnd, WM_APP_ESTADO)) error_y_salir(L"No se pudo iniciar la conexión.");

    MSG m;
    while (GetMessageW(&m, nullptr, 0, 0) > 0) {
        TranslateMessage(&m);
        DispatchMessageW(&m);
    }

    detener_trabajador(3000);
    delete logo;
    if (datosLogo) datosLogo->Release();
    GdiplusShutdown(gdiplus);
    WSACleanup();
    if (unica != nullptr) CloseHandle(unica);
    return static_cast<int>(m.wParam);
}
