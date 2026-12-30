// Captura de un rectángulo del escritorio virtual. GDI también cubre escritorios sin duplicación DXGI.
#include "kairos/kairos.h"

#ifdef _WIN32
#include <windows.h>  // WIN32_LEAN_AND_MEAN y NOMINMAX vienen de CMake

#include <new>

struct Duplication;
Duplication* open_duplication(unsigned w, unsigned h);
void close_duplication(Duplication* d);
bool copy_desktop(Duplication* d, void* bits, bool& cursor);

struct kr_capturer {
    Duplication* duplication = nullptr;
    HDC screen = nullptr;
    HDC memory = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ previous = nullptr;
    void* bits = nullptr;
    int x = 0, y = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    bool draw_cursor = true;  // entrada 041: con FEATURE_FLOW el puntero viaja aparte
};

extern "C" void kr_capturer_close(kr_capturer* c) {
    if (c == nullptr) return;
    close_duplication(c->duplication);
    if (c->memory != nullptr && c->previous != nullptr) SelectObject(c->memory, c->previous);
    if (c->bitmap != nullptr) DeleteObject(c->bitmap);
    if (c->memory != nullptr) DeleteDC(c->memory);
    if (c->screen != nullptr) ReleaseDC(nullptr, c->screen);
    delete c;
}

extern "C" kr_status kr_capturer_open(kr_capturer** out) {
    const kr_rect primary{0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    return kr_capturer_open_rect(&primary, out);
}

extern "C" kr_status kr_capturer_open_rect(const kr_rect* area, kr_capturer** out) {
    if (out == nullptr) return KR_ERR_ARGUMENT;
    *out = nullptr;
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    if (!area || area->left < x || area->top < y || area->right > x + GetSystemMetrics(SM_CXVIRTUALSCREEN) ||
        area->bottom > y + GetSystemMetrics(SM_CYVIRTUALSCREEN) || area->left >= area->right ||
        area->top >= area->bottom) return KR_ERR_ARGUMENT;

    auto* c = new (std::nothrow) kr_capturer();
    if (c == nullptr) return KR_ERR_SYSTEM;

    c->screen = GetDC(nullptr);
    c->x = area->left;
    c->y = area->top;
    const int w = area->right - area->left;
    const int h = area->bottom - area->top;
    if (c->screen == nullptr || w <= 0 || h <= 0) {
        kr_capturer_close(c);
        return KR_ERR_SYSTEM;
    }
    c->width = static_cast<uint32_t>(w);
    c->height = static_cast<uint32_t>(h);

    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;  // negativo: filas de arriba abajo
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    c->memory = CreateCompatibleDC(c->screen);
    c->bitmap = c->memory ? CreateDIBSection(c->screen, &info, DIB_RGB_COLORS, &c->bits, nullptr, 0) : nullptr;
    if (c->bitmap == nullptr || c->bits == nullptr) {
        kr_capturer_close(c);
        return KR_ERR_SYSTEM;
    }
    c->previous = SelectObject(c->memory, c->bitmap);
    // DXGI duplica solo la salida principal, incluso cuando otra tiene el mismo tamaño.
    if (!c->x && !c->y && w == GetSystemMetrics(SM_CXSCREEN) && h == GetSystemMetrics(SM_CYSCREEN))
        c->duplication = open_duplication(c->width, c->height);
    *out = c;
    return KR_OK;
}

extern "C" kr_status kr_capturer_frame(kr_capturer* c, kr_image* image) {
    if (c == nullptr || image == nullptr) return KR_ERR_ARGUMENT;
    // CAPTUREBLT incluye ventanas en capas (transparentes) en la imagen.
    bool drawCursor = true;
    const bool copied = c->duplication && copy_desktop(c->duplication, c->bits, drawCursor);
    if (!copied && c->duplication) {
        close_duplication(c->duplication);
        c->duplication = nullptr;
        drawCursor = true;
    }
    if (!copied && !BitBlt(c->memory, 0, 0, static_cast<int>(c->width), static_cast<int>(c->height), c->screen, c->x, c->y,
                SRCCOPY | CAPTUREBLT)) {
        return KR_ERR_SYSTEM;
    }
    // El origen virtual puede ser negativo. El punto activo no siempre está en la esquina.
    CURSORINFO cursor{};
    cursor.cbSize = sizeof cursor;
    ICONINFO icon{};
    if (drawCursor && c->draw_cursor && GetCursorInfo(&cursor) && (cursor.flags & CURSOR_SHOWING) && GetIconInfo(cursor.hCursor, &icon)) {
        DrawIconEx(c->memory, cursor.ptScreenPos.x - c->x - static_cast<int>(icon.xHotspot),
                   cursor.ptScreenPos.y - c->y - static_cast<int>(icon.yHotspot), cursor.hCursor,
                   0, 0, 0, nullptr, DI_NORMAL);
        if (icon.hbmColor) DeleteObject(icon.hbmColor);
        if (icon.hbmMask) DeleteObject(icon.hbmMask);
    }
    GdiFlush();
    image->pixels = static_cast<const uint8_t*>(c->bits);
    image->width = c->width;
    image->height = c->height;
    image->stride = c->width * 4u;
    return KR_OK;
}

extern "C" kr_status kr_capturer_draw_cursor(kr_capturer* c, int draw) {
    if (c == nullptr) return KR_ERR_ARGUMENT;
    c->draw_cursor = draw != 0;
    return KR_OK;
}

namespace {
// Las formas estándar del sistema son compartidas: LoadCursor devuelve siempre el mismo HCURSOR.
uint32_t cursor_shape(HCURSOR h) {
    static const struct { LPCWSTR id; uint32_t shape; } table[] = {
        {IDC_IBEAM, KR_CURSOR_IBEAM},       {IDC_HAND, KR_CURSOR_HAND},
        {IDC_WAIT, KR_CURSOR_WAIT},         {IDC_APPSTARTING, KR_CURSOR_APPSTARTING},
        {IDC_CROSS, KR_CURSOR_CROSS},       {IDC_SIZENS, KR_CURSOR_SIZENS},
        {IDC_SIZEWE, KR_CURSOR_SIZEWE},     {IDC_SIZENWSE, KR_CURSOR_SIZENWSE},
        {IDC_SIZENESW, KR_CURSOR_SIZENESW}, {IDC_SIZEALL, KR_CURSOR_SIZEALL},
        {IDC_NO, KR_CURSOR_NO},             {IDC_HELP, KR_CURSOR_HELP},
        {IDC_UPARROW, KR_CURSOR_UPARROW},
    };
    for (const auto& e : table)
        if (LoadCursorW(nullptr, e.id) == h) return e.shape;
    return KR_CURSOR_ARROW;
}
}  // namespace

extern "C" kr_status kr_capturer_cursor(kr_capturer* c, kr_cursor_state* state) {
    if (c == nullptr || state == nullptr) return KR_ERR_ARGUMENT;
    *state = kr_cursor_state{};
    CURSORINFO cursor{};
    cursor.cbSize = sizeof cursor;
    // Sin acceso al escritorio de entrada (pantalla bloqueada, UAC) no hay puntero que mostrar.
    if (!GetCursorInfo(&cursor)) return KR_OK;
    state->x = cursor.ptScreenPos.x - c->x;
    state->y = cursor.ptScreenPos.y - c->y;
    state->visible = (cursor.flags & CURSOR_SHOWING) && cursor.hCursor != nullptr && state->x >= 0 && state->y >= 0 &&
                     static_cast<uint32_t>(state->x) < c->width && static_cast<uint32_t>(state->y) < c->height;
    state->shape = cursor.hCursor ? cursor_shape(cursor.hCursor) : KR_CURSOR_ARROW;
    return KR_OK;
}

#else

extern "C" kr_status kr_capturer_open_rect(const kr_rect*, kr_capturer** out) {
    if (out) *out = nullptr;
    return KR_ERR_UNSUPPORTED;
}
extern "C" kr_status kr_capturer_draw_cursor(kr_capturer*, int) { return KR_ERR_UNSUPPORTED; }
extern "C" kr_status kr_capturer_cursor(kr_capturer*, kr_cursor_state*) { return KR_ERR_UNSUPPORTED; }

extern "C" kr_status kr_capturer_open(kr_capturer** out) {
    if (out != nullptr) *out = nullptr;
    return KR_ERR_UNSUPPORTED;
}
extern "C" kr_status kr_capturer_frame(kr_capturer*, kr_image*) { return KR_ERR_UNSUPPORTED; }
extern "C" void kr_capturer_close(kr_capturer*) {}

#endif
