// Inicio de Kairos Remote (diseño "Nébula", igual al panel web): menú lateral con íconos
// vectoriales, tarjetas de vidrio, el anillo de cuatro colores del logotipo alrededor del ID,
// ingreso segmentado del ID remoto y una franja con el estado real del panel y del equipo.
// Todo se dibuja con GDI+ (Windows Vista en adelante) y se adapta a cualquier tamaño y DPI.
#include "destination.h"
RectF passwordBox;
void openPrechat(uint32_t code);
RectF menu[4], prechatBox, requestBox, entryBox, recentBox;
std::wstring target, feedback;
bool editing = false;
int hover = 0;  // 1-4 menú, 5 copiar, 6 ID remoto, 7 conectar, 8 ver recientes
Image* icono = nullptr;
IStream* datosIcono = nullptr;

const uint32_t kVerde = 0x19e3a0, kRojo = 0xff3b5c, kAmbar = 0xffae1a, kAzul = 0x1f7bff;

// La vista no necesita el inventario completo (discos, volúmenes y usuarios).
std::wstring localName() {
    if (!savedName.empty()) return savedName;
    return systemName.empty() ? windowsDeviceName() : systemName;
}

std::wstring systemDescription() {
    OSVERSIONINFOEXW v{};
    v.dwOSVersionInfoSize = sizeof v;
    using VersionFn = LONG (WINAPI*)(OSVERSIONINFOEXW*);
    auto version = reinterpret_cast<VersionFn>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion"));
    std::wstring result = L"Windows";
    if (version && version(&v) == 0) {
        if (v.wProductType != VER_NT_WORKSTATION) result += L" Server";
        else if (v.dwMajorVersion == 10) result += v.dwBuildNumber >= 22000 ? L" 11" : L" 10";
        else if (v.dwMajorVersion == 6 && v.dwMinorVersion < 4) {
            const wchar_t* names[] = {L" Vista", L" 7", L" 8", L" 8.1"};
            result += names[v.dwMinorVersion];
        }
        if (v.wServicePackMajor) result += L" SP" + std::to_wstring(v.wServicePackMajor);
        result += L" (" + std::to_wstring(v.dwMajorVersion) + L"." + std::to_wstring(v.dwMinorVersion) +
                  L"." + std::to_wstring(v.dwBuildNumber) + L")";
    }
    SYSTEM_INFO si{};
    GetNativeSystemInfo(&si);
    switch (si.wProcessorArchitecture) {
        case PROCESSOR_ARCHITECTURE_AMD64: return result + L" · x64";
        case PROCESSOR_ARCHITECTURE_INTEL: return result + L" · x86";
        case PROCESSOR_ARCHITECTURE_ARM: return result + L" · arm";
        case 12: return result + L" · arm64";
        default: return result;
    }
}

// Letras separadas para rótulos en mayúsculas (espacio fino entre caracteres).
std::wstring espaciado(const wchar_t* t) {
    std::wstring r;
    for (const wchar_t* c = t; *c; ++c) {
        if (!r.empty()) r += L'\x200A';
        r += *c;
        if (*c == L' ') r += L"\x200A\x200A";
    }
    return r;
}

// ---- Íconos vectoriales (rejilla de 24 unidades, trazo redondeado) --------------------
enum Ico { IcoInicio, IcoRecientes, IcoFavoritos, IcoAjustes, IcoRecibir, IcoDar, IcoCopiar, IcoServidor,
           IcoCandado, IcoEquipo, IcoFlecha, IcoCheck, IcoCruz, IcoBack };

void dibujarIcono(Graphics& g, Ico tipo, REAL x, REAL y, REAL tam, uint32_t color, REAL trazo = 1.8f) {
    const auto estado = g.Save();
    g.TranslateTransform(x, y);
    g.ScaleTransform(tam / 24.f, tam / 24.f);
    Pen p(rgb(color), trazo);
    p.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    p.SetLineJoin(LineJoinRound);
    auto caja = [&](REAL a, REAL b, REAL w, REAL h, REAL r) {
        GraphicsPath path;
        redondeado(path, a, b, w, h, r);
        g.DrawPath(&p, &path);
    };
    switch (tipo) {
        case IcoInicio: {
            PointF techo[] = {PointF(3.5f, 11), PointF(12, 4), PointF(20.5f, 11)};
            g.DrawLines(&p, techo, 3);
            PointF casa[] = {PointF(5.5f, 9.5f), PointF(5.5f, 20), PointF(18.5f, 20), PointF(18.5f, 9.5f)};
            g.DrawLines(&p, casa, 4);
            g.DrawLine(&p, 10.f, 20.f, 10.f, 14.5f);
            g.DrawLine(&p, 10.f, 14.5f, 14.f, 14.5f);
            g.DrawLine(&p, 14.f, 14.5f, 14.f, 20.f);
            break;
        }
        case IcoRecientes:
            g.DrawEllipse(&p, 3.f, 3.f, 18.f, 18.f);
            g.DrawLine(&p, 12.f, 7.5f, 12.f, 12.f);
            g.DrawLine(&p, 12.f, 12.f, 15.5f, 14.f);
            break;
        case IcoFavoritos: {
            PointF e[10];
            for (int i = 0; i < 10; ++i) {
                const double a = -3.14159265 / 2 + i * 3.14159265 / 5;
                const double r = i % 2 ? 4.0 : 9.0;
                e[i] = PointF(static_cast<REAL>(12 + r * cos(a)), static_cast<REAL>(12.6 + r * sin(a)));
            }
            g.DrawPolygon(&p, e, 10);
            break;
        }
        case IcoAjustes:
            g.DrawEllipse(&p, 8.8f, 8.8f, 6.4f, 6.4f);
            g.DrawEllipse(&p, 4.5f, 4.5f, 15.f, 15.f);
            for (int i = 0; i < 8; ++i) {
                const double a = i * 3.14159265 / 4;
                g.DrawLine(&p, static_cast<REAL>(12 + 7.5 * cos(a)), static_cast<REAL>(12 + 7.5 * sin(a)),
                           static_cast<REAL>(12 + 10 * cos(a)), static_cast<REAL>(12 + 10 * sin(a)));
            }
            break;
        case IcoRecibir:
        case IcoDar: {
            caja(2.5f, 3.5f, 19.f, 13.f, 2.5f);
            g.DrawLine(&p, 8.f, 20.5f, 16.f, 20.5f);
            g.DrawLine(&p, 12.f, 16.5f, 12.f, 20.5f);
            const REAL punta = tipo == IcoRecibir ? 13.f : 7.f, cola = tipo == IcoRecibir ? 7.f : 13.f;
            g.DrawLine(&p, 12.f, cola, 12.f, punta);
            g.DrawLine(&p, 9.f, 10.f, 12.f, punta);
            g.DrawLine(&p, 15.f, 10.f, 12.f, punta);
            break;
        }
        case IcoCopiar:
            caja(8.5f, 8.5f, 12.f, 12.f, 2.5f);
            g.DrawLine(&p, 15.5f, 8.5f, 15.5f, 6.f);
            caja(3.5f, 3.5f, 12.f, 12.f, 2.5f);
            break;
        case IcoServidor:
            caja(3.f, 3.5f, 18.f, 7.f, 2.f);
            caja(3.f, 13.5f, 18.f, 7.f, 2.f);
            g.DrawLine(&p, 11.f, 7.f, 17.f, 7.f);
            g.DrawLine(&p, 11.f, 17.f, 17.f, 17.f);
            g.DrawLine(&p, 7.f, 7.f, 7.1f, 7.f);
            g.DrawLine(&p, 7.f, 17.f, 7.1f, 17.f);
            break;
        case IcoCandado:
            caja(4.5f, 10.5f, 15.f, 10.f, 2.5f);
            g.DrawArc(&p, 8.f, 3.5f, 8.f, 8.f, 180.f, 180.f);
            g.DrawLine(&p, 8.f, 7.5f, 8.f, 10.5f);
            g.DrawLine(&p, 16.f, 7.5f, 16.f, 10.5f);
            g.DrawLine(&p, 12.f, 14.5f, 12.f, 16.5f);
            break;
        case IcoEquipo:
            caja(2.5f, 3.5f, 19.f, 13.f, 2.5f);
            g.DrawLine(&p, 8.f, 20.5f, 16.f, 20.5f);
            g.DrawLine(&p, 12.f, 16.5f, 12.f, 20.5f);
            break;
        case IcoBack:
            g.TranslateTransform(24.f, 0.f);
            g.ScaleTransform(-1.f, 1.f);
            [[fallthrough]];
        case IcoFlecha:
            g.DrawLine(&p, 4.f, 12.f, 19.f, 12.f);
            g.DrawLine(&p, 13.f, 6.f, 19.f, 12.f);
            g.DrawLine(&p, 13.f, 18.f, 19.f, 12.f);
            break;
        case IcoCheck:
            g.DrawLine(&p, 5.f, 12.5f, 9.5f, 17.f);
            g.DrawLine(&p, 9.5f, 17.f, 19.f, 7.5f);
            break;
        case IcoCruz:
            g.DrawLine(&p, 6.5f, 6.5f, 17.5f, 17.5f);
            g.DrawLine(&p, 17.5f, 6.5f, 6.5f, 17.5f);
            break;
    }
    g.Restore(estado);
}

void cargar_icono(HINSTANCE instancia) {
    HRSRC r = FindResourceW(instancia, MAKEINTRESOURCEW(3), RT_RCDATA);
    if (!r) return;
    const DWORD n = SizeofResource(instancia, r);
    const void* src = LockResource(LoadResource(instancia, r));
    if (!src || CreateStreamOnHGlobal(nullptr, TRUE, &datosIcono) != S_OK) return;
    LARGE_INTEGER inicio = {};
    if (datosIcono->Write(src, n, nullptr) != S_OK || datosIcono->Seek(inicio, STREAM_SEEK_SET, nullptr) != S_OK) return;
    icono = Image::FromStream(datosIcono);
}

// Ondas de conexión en coordenadas relativas. Decorativas: no representan tráfico real.
void paintSignal(Graphics& g, RectF bounds, uint32_t color) {
    const REAL x = bounds.X, y = bounds.Y, w = bounds.Width, h = bounds.Height;
    const auto state = g.Save();
    g.SetClip(bounds);
    for (int i = 0; i < 22; ++i) {
        const REAL t = static_cast<REAL>(i) / 21;
        LinearGradientBrush gradient(PointF(x, y), PointF(x + w, y), rgb(color, 0), rgb(i < 12 ? color : kAzul, 95));
        Pen line(&gradient, 1.1f);
        g.DrawBezier(&line, x, y + h * (.38f + t * .38f), x + w * .30f, y + h * (1.5f - t * 1.46f),
                     x + w * .32f, y + h * (-.82f + t * 1.85f), x + w * .57f, y + h * (.54f + t * .15f));
        g.DrawBezier(&line, x + w * .57f, y + h * (.54f + t * .15f), x + w * .78f, y + h * (1.54f - t * 2.04f),
                     x + w * .81f, y + h * (-.55f + t * 1.1f), x + w * 1.04f, y + h * (.5f + t * .32f));
    }
    for (int i = 0; i < 2; ++i) {
        const REAL u = x + w * (i == 0 ? .57f : .84f), v = y + h * (i == 0 ? .61f : .27f);
        for (int j = 3; j > 0; --j) {
            const REAL r = static_cast<REAL>(j * j) * 1.5f;
            SolidBrush dot(rgb(color, j == 1 ? 230 : j == 2 ? 55 : 16));
            g.FillEllipse(&dot, u - r, v - r, r * 2, r * 2);
        }
    }
    g.Restore(state);
}

// ---- Piezas ----------------------------------------------------------------------

// Tarjeta de vidrio: relleno degradado, borde tenue, brillo superior y línea de acento.
void tarjetaVidrio(Graphics& g, RectF r, REAL radio, uint32_t tinte, bool resaltada = false) {
    GraphicsPath path;
    redondeado(path, r.X, r.Y, r.Width, r.Height, radio);
    LinearGradientBrush relleno(r, rgb(0x10264a, 235), rgb(0x0a1730, 235), LinearGradientModeVertical);
    g.FillPath(&relleno, &path);
    {
        LinearGradientBrush luz(RectF(r.X, r.Y - 1, r.Width, r.Height + 2), rgb(0xffffff, 16), rgb(0xffffff, 0),
                                LinearGradientModeVertical);
        Color c[] = {rgb(0xffffff, 16), rgb(0xffffff, 0), rgb(0xffffff, 0)};
        REAL pos[] = {0.f, .45f, 1.f};
        luz.SetInterpolationColors(c, pos, 3);
        g.FillPath(&luz, &path);
    }
    Pen borde(rgb(resaltada ? tinte : 0x78beff, resaltada ? 120 : 34), 1.f);
    g.DrawPath(&borde, &path);
    const REAL margen = radio * 1.2f;
    LinearGradientBrush acento(PointF(r.X + margen, r.Y), PointF(r.X + r.Width - margen, r.Y), rgb(tinte, 0), rgb(tinte, 0));
    Color colores[] = {rgb(tinte, 0), rgb(tinte, 230), rgb(tinte, 0)};
    REAL posiciones[] = {0.f, .5f, 1.f};
    acento.SetInterpolationColors(colores, posiciones, 3);
    Pen linea(&acento, 2.f);
    g.DrawLine(&linea, r.X + margen, r.Y + .5f, r.X + r.Width - margen, r.Y + .5f);
}

void cajaIcono(Graphics& g, RectF r, Ico tipo, uint32_t color) {
    GraphicsPath path;
    redondeado(path, r.X, r.Y, r.Width, r.Height, r.Width * .3f);
    SolidBrush fondo(rgb(color, 26));
    Pen borde(rgb(color, 70), 1.f);
    g.FillPath(&fondo, &path);
    g.DrawPath(&borde, &path);
    const REAL t = r.Width * .52f;
    dibujarIcono(g, tipo, r.X + (r.Width - t) / 2, r.Y + (r.Height - t) / 2, t, color);
}

// Botón principal con degradado de marca (o secundario de vidrio).
void botonMarca(Graphics& g, RectF r, const std::wstring& t, Ico tipo, bool principal, bool encima, REAL tam,
                bool apagado = false) {
    GraphicsPath path;
    redondeado(path, r.X, r.Y, r.Width, r.Height, std::min(12.f, r.Height * .3f));
    const uint32_t a = accent();
    if (principal && !apagado) {
        if (encima) {
            GraphicsPath halo;
            redondeado(halo, r.X - 3, r.Y - 2, r.Width + 6, r.Height + 6, std::min(15.f, r.Height * .34f));
            SolidBrush h(rgb(a, 40));
            g.FillPath(&h, &halo);
        }
        LinearGradientBrush relleno(r, rgb(encima ? 0x6ff7ff : 0x00f0ff), rgb(encima ? 0x4f9bff : 0x1f6fff),
                                    LinearGradientModeHorizontal);
        g.FillPath(&relleno, &path);
        LinearGradientBrush luz(RectF(r.X, r.Y - 1, r.Width, r.Height + 2), rgb(0xffffff, 60), rgb(0xffffff, 0),
                                LinearGradientModeVertical);
        Color c[] = {rgb(0xffffff, 60), rgb(0xffffff, 0), rgb(0xffffff, 0)};
        REAL pos[] = {0.f, .5f, 1.f};
        luz.SetInterpolationColors(c, pos, 3);
        g.FillPath(&luz, &path);
    } else {
        SolidBrush relleno(rgb(0x78beff, encima && !apagado ? 30 : 14));
        Pen borde(rgb(apagado ? 0x5a6f8c : a, encima && !apagado ? 150 : 70), 1.f);
        g.FillPath(&relleno, &path);
        g.DrawPath(&borde, &path);
    }
    const uint32_t letra = principal && !apagado ? 0x02101f : (apagado ? 0x6e85a3 : kTexto);
    if (t.empty()) {
        const REAL icon = std::min(tam * 1.25f, r.Width);
        dibujarIcono(g, tipo, r.X + (r.Width - icon) / 2, r.Y + (r.Height - icon) / 2, icon, letra, 2.f);
        return;
    }
    const auto medida = measureText(g, t, L"Segoe UI", FontStyleBold, tam, true);
    const REAL ic = tam * 1.25f, sep = tam * .55f;
    const REAL total = medida.Width + ic + sep;
    const REAL x0 = r.X + (r.Width - total) / 2;
    dibujarIcono(g, tipo, x0, r.Y + (r.Height - ic) / 2, ic, letra, 2.f);
    SolidBrush b(rgb(letra));
    g.DrawString(t.c_str(), -1, uiFont(L"Segoe UI", FontStyleBold, tam),
                 PointF(x0 + ic + sep, r.Y + (r.Height - medida.Height) / 2), StringFormat::GenericTypographic(), &b);
}

// Anillo del logotipo: cuatro arcos (verde, rojo, ámbar, azul) con brillo y el ícono al centro.
void anilloMarca(Graphics& g, REAL cx, REAL cy, REAL d, bool simple) {
    if (!simple) {
        GraphicsPath halo;
        halo.AddEllipse(cx - d * .75f, cy - d * .75f, d * 1.5f, d * 1.5f);
        PathGradientBrush brillo(&halo);
        brillo.SetCenterColor(rgb(0x00c8ff, 58));
        Color borde = rgb(0x00c8ff, 0);
        INT n = 1;
        brillo.SetSurroundColors(&borde, &n);
        g.FillPath(&brillo, &halo);
    }
    const uint32_t colores[] = {kRojo, kAmbar, kAzul, kVerde};  // desde arriba, en sentido horario
    const REAL grosor = d * .075f;
    const RectF caja(cx - d / 2 + grosor / 2, cy - d / 2 + grosor / 2, d - grosor, d - grosor);
    for (int i = 0; i < 4; ++i) {
        Pen resplandor(rgb(colores[i], 50), grosor * 2.2f);
        g.DrawArc(&resplandor, caja, -90.f + i * 90.f + 3.f, 84.f);
        Pen arco(rgb(colores[i]), grosor);
        arco.SetStartCap(LineCapRound);
        arco.SetEndCap(LineCapRound);
        g.DrawArc(&arco, caja, -90.f + i * 90.f + 4.f, 82.f);
    }
    Pen guia(rgb(0x00e5ff, 60), 1.f);
    REAL guiones[] = {2.f, 4.f};
    guia.SetDashPattern(guiones, 2);
    g.DrawEllipse(&guia, cx - d * .36f, cy - d * .36f, d * .72f, d * .72f);
    if (icono && icono->GetLastStatus() == Ok) {
        const REAL t = d * .5f;
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.DrawImage(icono, RectF(cx - t / 2, cy - t / 2, t, t));
    } else {
        dibujarIcono(g, IcoEquipo, cx - d * .2f, cy - d * .2f, d * .4f, accent(), 2.f);
    }
}

// Mosaico de información con ícono, rótulo, valor y detalle.
void mosaico(Graphics& g, RectF r, Ico tipo, uint32_t color, const std::wstring& rotulo, const std::wstring& valor,
             uint32_t colorValor, const std::wstring& detalle, REAL u) {
    cachedPiece(g, 3 + static_cast<int>(tipo), r, color, [&](Graphics& layer) {
        tarjetaVidrio(layer, r, 14.f * u, color);
    });
    const REAL ic = std::min(r.Height * .52f, 40.f * u);
    const REAL px = r.X + 16.f * u;
    cajaIcono(g, RectF(px, r.Y + (r.Height - ic) / 2, ic, ic), tipo, color);
    const REAL tx = px + ic + 14.f * u, tw = r.X + r.Width - tx - 12.f * u;
    if (tw < 40) return;
    const REAL fila = r.Height / 3.4f;
    const REAL y0 = r.Y + (r.Height - fila * 2.6f) / 2;
    texto(g, rotulo, L"Segoe UI", FontStyleBold, ajustar(g, rotulo, L"Segoe UI", FontStyleBold, 11.5f * u, tw), 0x8199b8,
          RectF(tx, y0, tw, fila * .8f), StringAlignmentNear);
    texto(g, valor, L"Segoe UI", FontStyleBold, ajustar(g, valor, L"Segoe UI", FontStyleBold, 16.f * u, tw), colorValor,
          RectF(tx, y0 + fila * .8f, tw, fila), StringAlignmentNear);
    texto(g, detalle, L"Segoe UI", FontStyleRegular, ajustar(g, detalle, L"Segoe UI", FontStyleRegular, 12.5f * u, tw),
          0x93abc8, RectF(tx, y0 + fila * 1.8f, tw, fila * .8f), StringAlignmentNear);
}

uint32_t colorEstado(Estado e) {
    switch (e) {
        case Estado::EnLinea: return kVerde;
        case Estado::SinConexion: return kAmbar;
        case Estado::Iniciando:
        case Estado::Conectando: return accent();
        default: return kRojo;
    }
}

std::wstring sinEsquema(const std::wstring& url) {
    const size_t p = url.find(L"://");
    return p == std::wstring::npos ? url : url.substr(p + 3);
}

// ---- Pantalla ----------------------------------------------------------------------

void paintDevices(Graphics& g, RectF area, REAL scale, const Vista& view, HDC dc);
int deviceHit(REAL x, REAL y);

struct HomeLayout {
    bool rail;
    REAL u, lado, pad, x0, ancho, y0;
    bool angosto;
    REAL tTitulo, hEnc;
    RectF wave;

    HomeLayout(REAL w, REAL h) {
        rail = w < 900;
        u = std::clamp(std::min(w / 1440.f, h / 860.f) * 1.08f, .72f, 2.4f);
        lado = rail ? std::max(60.f, 64.f * u) : std::clamp(236.f * u, 212.f, 340.f);
        pad = std::max(16.f, 34.f * u);
        x0 = lado + pad;
        ancho = page == 2 ? w - x0 - pad : std::min(w - x0 - pad, 1520.f * u);
        y0 = std::max(14.f, 26.f * u);
        angosto = ancho < 700;
        tTitulo = angosto ? 24.f * u : 32.f * u;
        hEnc = angosto ? tTitulo * 2.6f : tTitulo * 3.3f;
        wave = RectF(x0 + ancho * .42f, 0, w - x0 - ancho * .42f, y0 + hEnc + 10.f * u);
    }
};

RECT paintBounds(RectF box, REAL margin = 5.f) {
    box.Inflate(margin, margin);
    return {static_cast<LONG>(std::floor(box.X)), static_cast<LONG>(std::floor(box.Y)),
            static_cast<LONG>(std::ceil(box.GetRight())), static_cast<LONG>(std::ceil(box.GetBottom()))};
}

bool needsPaint(HDC dc, RectF box) {
    const RECT bounds = paintBounds(box);
    return RectVisible(dc, &bounds) != FALSE;
}

void paintHome(Graphics& g, REAL w, REAL h, const Vista& v, const Presentacion& p, const HomeLayout& layout, HDC dc) {
    const uint32_t a = accent();
    const bool simple = groups[Appearance].fields[2].value != 0;
    const auto& [rail, u, lado, pad, x0, ancho, y0, angosto, tTitulo, hEnc, wave] = layout;
    auto etiqueta = [&](RectF r, const std::wstring& t, REAL tam, uint32_t color, bool negrita = false,
                        StringAlignment al = StringAlignmentNear) {
        const INT estilo = negrita ? FontStyleBold : FontStyleRegular;
        texto(g, t, L"Segoe UI", estilo, ajustar(g, t, L"Segoe UI", estilo, tam, r.Width), color, r, al);
    };

    // Menú lateral.
    if (needsPaint(dc, RectF(0, 0, lado, h))) {
        REAL ym = 26.f * u;
        const bool brand = !rail && logo && logo->GetLastStatus() == Ok;
        const bool symbol = !brand && icono && icono->GetLastStatus() == Ok;
        const REAL lw = brand ? lado - 44.f * u : lado * .6f;
        const REAL lh = brand ? lw * 240.f / 984.f : lw;
        cachedPiece(g, 0, RectF(0, 0, lado, h), brand ? 1 : symbol ? 2 : 0, [&](Graphics& layer) {
            RectF zona(0, 0, lado, h);
            LinearGradientBrush fondo(zona, rgb(0x081429, 245), rgb(0x040b18, 245), LinearGradientModeVertical);
            layer.FillRectangle(&fondo, zona);
            Pen linea(rgb(0x78beff, 30), 1.f);
            layer.DrawLine(&linea, lado - .5f, 0.f, lado - .5f, h);
            if (brand || symbol) {
                layer.SetInterpolationMode(InterpolationModeHighQualityBicubic);
                layer.DrawImage(brand ? logo : icono, RectF(brand ? 22.f * u : (lado - lw) / 2, ym, lw, lh));
            }
        });
        if (brand || symbol) ym += lh + (brand ? 30.f : 22.f) * u;
        if (!rail) {
            etiqueta(RectF(26.f * u, ym, lado - 40.f * u, 18.f * u), espaciado(L"MENÚ"), 10.5f * u, 0x8199b8, true);
            ym += 26.f * u;
        }
        const wchar_t* nombres[] = {L"Inicio", L"Recientes", L"Mis equipos", L"Ajustes"};
        const Ico iconos[] = {IcoInicio, IcoRecientes, IcoEquipo, IcoAjustes};
        const REAL alto = std::max(40.f, 46.f * u), mx = rail ? 8.f : 14.f * u;
        for (int i = 0; i < 4; ++i) {
            menu[i] = RectF(mx, ym + i * (alto + 6.f * u), lado - mx * 2, alto);
            if (!needsPaint(dc, RectF(0, menu[i].Y, lado, alto))) continue;
            const bool activo = i == page, encima = hover == i + 1;
            if (activo || encima) {
                GraphicsPath path;
                redondeado(path, menu[i].X, menu[i].Y, menu[i].Width, menu[i].Height, 12.f * std::min(u, 1.4f));
                if (activo) {
                    LinearGradientBrush f(menu[i], rgb(a, 44), rgb(kAzul, 6), LinearGradientModeHorizontal);
                    g.FillPath(&f, &path);
                    Pen b(rgb(a, 55), 1.f);
                    g.DrawPath(&b, &path);
                    SolidBrush barra(rgb(a));
                    SolidBrush resplandor(rgb(a, 60));
                    g.FillRectangle(&resplandor, 0.f, menu[i].Y + 8, 6.f, menu[i].Height - 16);
                    g.FillRectangle(&barra, 0.f, menu[i].Y + 9, 3.f, menu[i].Height - 18);
                } else {
                    SolidBrush f(rgb(0x78beff, 16));
                    g.FillPath(&f, &path);
                }
            }
            const REAL ic = 21.f * std::min(u, 1.6f);
            const REAL ix = rail ? menu[i].X + (menu[i].Width - ic) / 2 : menu[i].X + 14.f * u;
            dibujarIcono(g, iconos[i], ix, menu[i].Y + (alto - ic) / 2, ic, activo ? a : 0xbacde4);
            if (!rail)
                etiqueta(RectF(ix + ic + 13.f * u, menu[i].Y, menu[i].Width - ic - 34.f * u, alto), nombres[i], 14.5f * u,
                         activo ? kTexto : 0xbacde4, activo);
        }
        // Pie del menú: estado de la conexión y versión.
        if (!rail && h > 560 && needsPaint(dc, RectF(0, h - 120 * u, lado, 120 * u))) {
            const REAL ch = 70.f * u;
            RectF tarjeta(14.f * u, h - ch - 46.f * u, lado - 28.f * u, ch);
            tarjetaVidrio(g, tarjeta, 14.f * u, colorEstado(v.estado));
            const uint32_t c = colorEstado(v.estado);
            const REAL pt = 9.f * u, px = tarjeta.X + 16.f * u, py = tarjeta.Y + ch * .36f - pt / 2;
            SolidBrush halo(rgb(c, 60)), punto(rgb(c));
            g.FillEllipse(&halo, px - pt * .6f, py - pt * .6f, pt * 2.2f, pt * 2.2f);
            g.FillEllipse(&punto, px, py, pt, pt);
            etiqueta(RectF(px + pt + 10.f * u, tarjeta.Y + ch * .12f, tarjeta.Width - 44.f * u, ch * .46f), p.chip.texto,
                     14.f * u, kTexto, true);
            etiqueta(RectF(px, tarjeta.Y + ch * .54f, tarjeta.Width - 30.f * u, ch * .34f), sinEsquema(g_config.url_texto),
                     11.5f * u, 0x8199b8);
            const std::string ver = kr_version();
            etiqueta(RectF(22.f * u, h - 38.f * u, lado - 40.f * u, 24.f * u),
                     L"Kairos Remote " + std::wstring(ver.begin(), ver.end()) + L"  ·  " +
                         std::to_wstring(sizeof(void*) * 8) + L" bits",
                     11.5f * u, 0x6e85a3);
        }
    }
    if (!needsPaint(dc, RectF(lado, 0, w - lado, h))) return;
    // Encabezado con chip de estado.
    const wchar_t* titulos[] = {L"Asistencia remota", L"Recientes", L"Mis equipos", L"Ajustes"};
    const wchar_t* cejas[] = {L"CENTRO DE CONEXIÓN", L"HISTORIAL", L"MI CUENTA", L"CONFIGURACIÓN"};
    if (needsPaint(dc, RectF(x0, 0, ancho, y0 + hEnc))) {
        SolidBrush linea(rgb(a));
        const REAL cy = y0 + 9.f * u;
        g.FillRectangle(&linea, x0, cy - 1.f, 18.f * u, 2.f);
        etiqueta(RectF(x0 + 26.f * u, y0, ancho * .6f, 18.f * u), espaciado(cejas[page]), 11.f * u, a, true);
        etiqueta(RectF(x0 - 2.f, y0 + 20.f * u, ancho * .62f, tTitulo * 1.45f), titulos[page], tTitulo, kTexto, true);
        if (!angosto)
            etiqueta(RectF(x0, y0 + 20.f * u + tTitulo * 1.45f, ancho * .55f, 22.f * u),
                     page == 0 ? L"Recibí ayuda compartiendo tu ID o asistí a otro equipo ingresando el suyo."
                               : page == 2 ? L"Hacé doble clic en un equipo para conectarte."
                                           : L"Tus sesiones aparecerán acá cuando la asistencia remota esté habilitada.",
                     14.5f * u, 0x93abc8);
        // Chip de estado arriba a la derecha.
        const REAL tc = 13.f * std::min(u, 1.6f);
        const auto medida = measureText(g, p.chip.texto, L"Segoe UI", FontStyleBold, tc);
        const REAL pt = tc * .55f, rel = tc * 1.1f;
        const REAL cw = medida.Width + pt + rel * 2.2f, chh = tc * 2.4f;
        const REAL cx = x0 + ancho - cw, cyc = y0 + 4.f * u;
        if (!angosto || ancho > 420) {
            GraphicsPath chip;
            redondeado(chip, cx, cyc, cw, chh, chh / 2);
            SolidBrush bf(rgb(p.chip.fondo, 230));
            Pen pb(rgb(p.chip.borde), 1.f);
            g.FillPath(&bf, &chip);
            g.DrawPath(&pb, &chip);
            SolidBrush halo(rgb(p.chip.punto, 70)), bp(rgb(p.chip.punto));
            const REAL px = cx + rel, py = cyc + chh / 2 - pt / 2;
            g.FillEllipse(&halo, px - pt * .6f, py - pt * .6f, pt * 2.2f, pt * 2.2f);
            g.FillEllipse(&bp, px, py, pt, pt);
            texto(g, p.chip.texto, L"Segoe UI", FontStyleBold, tc, p.chip.letra, RectF(px + pt + rel * .6f, cyc, cw, chh),
                  StringAlignmentNear);
        }
    }
    if (page) boton = prechatBox = requestBox = entryBox = recentBox = RectF();
    const REAL top = y0 + hEnc + 6.f * u;
    const REAL gap = std::max(12.f, 20.f * u);

    if (page == 2) {
        paintDevices(g, RectF(x0, top, ancho, h - top - 14 * u), u, v, dc);
        return;
    }
    if (page == 1) {
        const REAL ch = std::min(h - top - pad, 300.f * u);
        RectF r(x0, top, ancho, ch);
        tarjetaVidrio(g, r, 20.f * u, a);
        const REAL ic = std::min(64.f * u, ch * .3f);
        cajaIcono(g, RectF(x0 + (ancho - ic) / 2, top + ch * .2f, ic, ic), IcoRecientes, a);
        etiqueta(RectF(x0, top + ch * .2f + ic + 12.f * u, ancho, 30.f * u),
                 L"Todavía no hay sesiones", 19.f * u, kTexto, true,
                 StringAlignmentCenter);
        etiqueta(RectF(x0 + 20, top + ch * .2f + ic + 44.f * u, ancho - 40, 24.f * u),
                 L"Los equipos que asistas aparecerán acá con fecha y duración.",
                 14.f * u, 0x93abc8, false, StringAlignmentCenter);
        return;
    }

    // Franja inferior de información (si hay lugar).
    const REAL hMos = angosto ? 0.f : std::max(74.f, 92.f * u);
    const REAL libre = h - top - pad - (hMos > 0 ? hMos + gap : 0.f);
    const bool apilar = angosto;
    const REAL cardH = apilar ? std::min((libre - gap) / 2, 340.f * u) : std::min(libre, 440.f * u);
    const REAL anchoRec = apilar ? ancho : (ancho - gap) * .57f;
    const REAL anchoDar = apilar ? ancho : ancho - gap - anchoRec;
    RectF rec(x0, top, anchoRec, cardH);
    RectF dar(apilar ? x0 : x0 + anchoRec + gap, apilar ? top + cardH + gap : top, anchoDar, cardH);
    const REAL radio = 20.f * std::min(u, 1.6f);
    const bool shortCard = cardH < 195.f;
    const REAL ip = shortCard ? 10.f : std::max(16.f, 28.f * u);

    // El halo del anillo puede llegar hasta la tarjeta contigua.
    const REAL zonaAnillo = std::min(cardH * .72f, rec.Width * .34f);
    const bool conAnillo = zonaAnillo > 110 && rec.Width > 460;
    const RectF cards(rec.X, rec.Y, ancho, dar.GetBottom() - rec.Y);
    if (needsPaint(dc, cards)) {
        cachedPiece(g, 1, cards, editing, [&](Graphics& layer) {
            tarjetaVidrio(layer, rec, radio, a);
            if (conAnillo)
                anilloMarca(layer, rec.X + rec.Width - ip - zonaAnillo / 2, rec.Y + cardH * .56f, zonaAnillo, simple);
            tarjetaVidrio(layer, dar, radio, 0x78afff, editing);
        });
    }

    // ---- Recibir asistencia ----
    if (needsPaint(dc, rec)) {
        const REAL ic = shortCard ? 26.f : std::max(34.f, std::min(46.f * u, cardH * .17f));
        cajaIcono(g, RectF(rec.X + ip, rec.Y + ip, ic, ic), IcoRecibir, a);
        const REAL tx = rec.X + ip + ic + 14.f * u;
        etiqueta(RectF(tx, rec.Y + ip - 2, rec.Width - (tx - rec.X) - ip, ic * .6f), L"Recibir asistencia", 20.f * u,
                 kTexto, true);
        etiqueta(RectF(tx, rec.Y + ip + ic * .55f, rec.Width - (tx - rec.X) - ip, ic * .48f),
                 L"Compartí este ID con tu técnico de confianza.", 13.5f * u, 0x93abc8);
        const REAL izq = rec.X + ip;
        const REAL disponible = rec.Width - ip * 2 - (conAnillo ? zonaAnillo + 16.f * u : 0.f);
        const REAL yId = rec.Y + ip + ic + (shortCard ? 2.f : std::max(10.f, cardH * .09f));
        const std::wstring codigo = groups[3].fields[0].value ? std::wstring(L"••• ••• •••") : formatear_codigo(v.codigo);
        const REAL escalaId = groups[1].fields[1].value == 1 ? 1.2f : groups[1].fields[1].value == 2 ? .8f : 1.f;
        const REAL hBoton = shortCard ? 26.f : std::max(38.f, std::min(48.f * u, cardH * .16f));
        const REAL hId = std::max(18.f, cardH - (yId - rec.Y) - 18.f * u - hBoton - ip - 26.f * u);
        // Entrada 058: «TU ID» y el número forman un grupo compacto, centrado entre el encabezado y «Copiar ID»
        // (antes el número se centraba en todo el alto libre y quedaba lejos de su etiqueta).
        const REAL libreId = hId + 18.f * u;
        REAL tamId = std::min(libreId * .52f, 50.f * u * escalaId);
        tamId = ajustar(g, codigo, L"Segoe UI", FontStyleBold, tamId, disponible);
        const REAL altoId = tamId * 1.2f, rotulo = 20.f * u;
        const REAL yGrupo = yId + std::max(0.f, (libreId - rotulo - altoId) / 2);
        etiqueta(RectF(izq, yGrupo, disponible, rotulo), espaciado(L"TU ID"), 12.f * u, 0x8fb3d9, true);
        {
            Font f(L"Segoe UI", tamId, FontStyleBold, UnitPixel);
            RectF caja(izq - tamId * .05f, yGrupo + rotulo, disponible, altoId);
            LinearGradientBrush relleno(caja, rgb(v.codigo ? 0xffffff : 0x6e85a3), rgb(v.codigo ? 0x8ff6ff : 0x6e85a3),
                                        LinearGradientModeVertical);
            StringFormat fmt;
            fmt.SetLineAlignment(StringAlignmentCenter);
            g.DrawString(codigo.c_str(), -1, &f, caja, &fmt, &relleno);
        }
        const REAL yB = rec.Y + cardH - ip - hBoton - 22.f * u;
        const REAL wB = std::min(disponible, std::max(170.f, 210.f * u));
        boton = RectF(izq, yB, wB, hBoton);
        const bool sinCopia = groups[3].fields[1].value != 0;
        botonMarca(g, boton, sinCopia ? L"Copia desactivada" : copiado ? L"ID copiado" : L"Copiar ID",
                   copiado ? IcoCheck : IcoCopiar, true, hover == 5, 14.5f * u, sinCopia || v.codigo == 0);
        // Línea de estado.
        const uint32_t c = colorEstado(v.estado);
        const REAL pt = 7.f * u, ly = rec.Y + cardH - ip - 4.f * u;
        SolidBrush punto(rgb(c));
        g.FillEllipse(&punto, izq, ly - pt / 2 + 1, pt, pt);
        etiqueta(RectF(izq + pt + 8.f * u, ly - 10.f * u, rec.Width - ip * 2 - pt - 8.f * u, 22.f * u), p.detalle,
                 12.5f * u, 0x93abc8);
    }

    // ---- Dar asistencia ----
    if (needsPaint(dc, dar)) {
        const REAL ic = shortCard ? 26.f : std::max(34.f, std::min(46.f * u, cardH * .17f));
        cajaIcono(g, RectF(dar.X + ip, dar.Y + ip, ic, ic), IcoDar, 0x78afff);
        const REAL tx = dar.X + ip + ic + 14.f * u;
        etiqueta(RectF(tx, dar.Y + ip - 2, dar.Width - (tx - dar.X) - ip, ic * .6f), L"Dar asistencia", 20.f * u,
                 kTexto, true);
        etiqueta(RectF(tx, dar.Y + ip + ic * .55f, dar.Width - (tx - dar.X) - ip, ic * .48f),
                 L"Ingresá el ID del equipo que vas a asistir.", 13.5f * u, 0x93abc8);
        const REAL izq = dar.X + ip, anchoIn = dar.Width - ip * 2;
        const bool compact = cardH < 265.f * u || cardH < 230.f;
        const REAL hBoton = std::min(48.f * u, cardH * .16f);
        const REAL yB = dar.Y + cardH - (compact ? 4.f : ip) - hBoton - 22.f * u;
        const REAL arriba = dar.Y + ip + ic + (compact ? 2.f : 10.f * u);
        const REAL gapIn = compact ? 3.f : 8.f * u;
        const REAL hRot = compact ? 0.f : 20.f * u;
        const REAL hCampo = std::clamp((yB - arriba - hRot - 2 * gapIn) / 2, 16.f, 56.f * u);
        const REAL hPass = hCampo;
        const REAL yR = arriba + std::max(0.f, (yB - arriba - hRot - hCampo - hPass - gapIn * 2) / 2);
        if (!compact) etiqueta(RectF(izq, yR, anchoIn, hRot), espaciado(L"ID DEL EQUIPO REMOTO"), 11.f * u, 0x8199b8, true);
        const REAL yC = yR + hRot;
        entryBox = RectF(izq, yC, anchoIn, hCampo);
        passwordBox = RectF(izq, yC + hCampo + gapIn, anchoIn, hCampo);
        const REAL eyeSize = std::min(hCampo, 46.f * u);
        homeEye = RectF(izq + anchoIn - eyeSize - 4, passwordBox.Y, eyeSize, hCampo);
        fieldSurface(g, passwordBox, GetFocus() == destinationPassword);
        drawEye(g, homeEye, !SendMessageW(destinationPassword, EM_GETPASSWORDCHAR, 0, 0), hover == 9);
        // Tres bloques de tres cifras.
        const REAL sep = 10.f * u, bw = (anchoIn - sep * 2) / 3;
        const REAL tamDig = ajustar(g, L"000", L"Segoe UI", FontStyleBold, std::min(hCampo * .52f, 30.f * u), bw - 12);
        for (int b = 0; b < 3; ++b) {
            RectF r(izq + b * (bw + sep), yC, bw, hCampo);
            GraphicsPath path;
            redondeado(path, r.X, r.Y, r.Width, r.Height, std::min(12.f, hCampo * .25f));
            const bool activo = editing && static_cast<int>(target.size()) / 3 == b && target.size() < 9;
            SolidBrush fondo(rgb(0x040c1a, 200));
            g.FillPath(&fondo, &path);
            if (activo) {
                Pen glow(rgb(a, 60), 5.f);
                g.DrawPath(&glow, &path);
            }
            Pen borde(rgb(activo ? a : editing || hover == 6 ? 0x4f7fb0 : 0x2c4668), activo ? 1.6f : 1.f);
            g.DrawPath(&borde, &path);
            std::wstring grupo;
            for (size_t k = 0; k < 3; ++k) {
                const size_t idx = b * 3 + k;
                grupo += idx < target.size() ? target[idx] : L'•';
                if (k < 2) grupo += L' ';
            }
            const bool vacio = target.size() <= static_cast<size_t>(b * 3);
            texto(g, grupo, L"Segoe UI", FontStyleBold, tamDig, vacio ? 0x3d5677 : kTexto, r, StringAlignmentCenter);
        }
        const REAL chatW = std::min(102.f * u, anchoIn * .36f);
        prechatBox = RectF(izq, yB, chatW, hBoton);
        requestBox = RectF(prechatBox.GetRight() + 8*u, yB, anchoIn - chatW - 8*u, hBoton);
        botonMarca(g, prechatBox, chatW < 72*u ? L"" : L"Chat", IcoDar, false, hover == 18, 13*u);
        botonMarca(g, requestBox, L"Conectar", IcoFlecha, true, hover == 7, 14.5f * u);
        const std::wstring aviso = !feedback.empty() ? feedback
                                   : target.empty() && !editing ? L"Hacé clic en las casillas y escribí las 9 cifras."
                                                                : L"Enter para conectar · Esc para borrar";
        etiqueta(RectF(izq, yB + hBoton + 1.f, anchoIn, 22.f * u), aviso, 12.5f * u,
                 feedback.empty() ? 0x8199b8 : 0xffd27a, false, StringAlignmentCenter);
    }

    // ---- Franja de información ----
    if (hMos > 0) {
        const REAL ym2 = top + cardH + gap;
        if (ym2 + hMos <= h - 8 && needsPaint(dc, RectF(x0, ym2, ancho, hMos))) {
            const REAL mw = (ancho - gap * 2) / 3;
            static const auto system = systemDescription();
            const uint32_t ce = colorEstado(v.estado);
            mosaico(g, RectF(x0, ym2, mw, hMos), IcoServidor, ce, espaciado(L"PANEL DE SOPORTE"), p.chip.texto, ce,
                    sinEsquema(g_config.url_texto), u);
            const bool cifrado = g_config.url.https;
            mosaico(g, RectF(x0 + mw + gap, ym2, mw, hMos), IcoCandado, cifrado ? kVerde : kAmbar,
                    espaciado(L"CONEXIÓN"), cifrado ? L"Cifrada con TLS 1.3" : L"Local sin cifrar",
                    cifrado ? kTexto : kAmbar,
                    cifrado ? L"Certificado del panel verificado" : L"Solo para pruebas en este equipo", u);
            const auto nombre = localName();
            mosaico(g, RectF(x0 + (mw + gap) * 2, ym2, mw, hMos), IcoEquipo, a, espaciado(L"ESTE EQUIPO"),
                    nombre.empty() ? L"Windows" : nombre, kTexto, system, u);
        }
    }
}

// Zona interactiva bajo el puntero (para el resaltado y el cursor de mano).
int hitTest(REAL x, REAL y) {
    for (int i = 0; i < 4; ++i)
        if (menu[i].Contains(x, y)) return i + 1;
    if (page == 2) return deviceHit(x, y);
    if (page == 0) {
        if (boton.Contains(x, y)) return 5;
        if (homeEye.Contains(x, y)) return 9;
        if (entryBox.Contains(x, y)) return 6;
        if (prechatBox.Contains(x, y)) return 18;
        if (requestBox.Contains(x, y)) return 7;
        if (recentBox.Contains(x, y)) return 8;
    }
    return 0;
}

void validateTarget(bool chatOnly = false) {
    editing = true;
    const EstadoSesion s = leer_sesion();
    const auto status = checkDestination(target, leer_vista().codigo);
    if (status == Destination::invalid) feedback = L"Ingresá un ID válido de nueve cifras.";
    else if (status == Destination::self) feedback = L"Es el ID de este equipo.";
    else if (s.relay != EstadoRelay::Conectado) feedback = L"Sin conexión con el servicio de sesiones. Se reintenta solo.";
    else {
        const uint32_t codigo = static_cast<uint32_t>(std::wcstoul(target.c_str(), nullptr, 10));
        if (chatOnly) { feedback.clear(); openPrechat(codigo); return; }
        Password password;
        if (!password.read(destinationPassword)) {
            feedback = L"Contraseña inválida o de más de 128 bytes.";
            return;
        }
        SendMessageW(destinationPassword, EM_SETPASSWORDCHAR, L'•', 0);
        SetWindowTextW(destinationPassword, L"");
        SendMessageW(destinationPassword, EM_EMPTYUNDOBUFFER, 0, 0);
        feedback = openTab(codigo, password.bytes, password.size) ? L""
                                        : L"No se pudo enviar la solicitud. Probá de nuevo.";
    }
}
