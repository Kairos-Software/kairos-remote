#pragma once

#include "kairos/kairos.h"
#include <windows.h>
#include <algorithm>
#include <cstring>

// Ventana móvil. La cuenta pertenece al equipo y sobrevive a las reconexiones del relay.
class AccessAttempts {
    ULONGLONG failures[5]{};
    unsigned count = 0;
    ULONGLONG until = 0;
    static constexpr ULONGLONG interval = 600000;
public:
    bool blocked(ULONGLONG now) const { return now < until; }
    bool verify(ULONGLONG now, bool enabled, const uint8_t expected[32], const uint8_t received[32]) {
        if (blocked(now)) return false;
        volatile unsigned diff = 0;
        for (int i = 0; i < 32; ++i) diff |= static_cast<unsigned>(expected[i] ^ received[i]);
        if (enabled && diff == 0) return true;
        unsigned kept = 0;
        for (unsigned i = 0; i < count; ++i)
            if (now - failures[i] < interval) failures[kept++] = failures[i];
        failures[kept++] = now;
        count = kept;
        if (count == 5) {
            until = now + interval;
            count = 0;
        }
        return false;
    }
};

// Dibujo y puntero usan el mismo rectángulo, calculado con el tamaño del cuadro actual.
inline RECT viewer_image_rect(float width, float height, float bar, uint32_t fw, uint32_t fh) {
    if (width <= 0 || height <= bar || !fw || !fh) return {};
    const float scale = std::min(width / fw, (height - bar) / fh);
    const LONG w = static_cast<LONG>(fw * scale), h = static_cast<LONG>(fh * scale);
    const LONG x = static_cast<LONG>((width - w) / 2), y = static_cast<LONG>(bar + (height - bar - h) / 2);
    return {x, y, x + w, y + h};
}

inline bool normalize_point(const RECT& image, POINT p, bool dragging, kr_msg_input& m) {
    if (image.right <= image.left || image.bottom <= image.top || (!dragging && !PtInRect(&image, p))) return false;
    auto scale = [](LONG pos, LONG start, LONG end) -> uint32_t {
        if (pos <= start) return 0;
        if (pos >= end - 1) return 65535;
        return static_cast<uint32_t>(MulDiv(pos - start, 65535, end - start - 1));
    };
    m.x = scale(p.x, image.left, image.right);
    m.y = scale(p.y, image.top, image.bottom);
    return true;
}

inline bool extended_key(uint32_t key) {
    return (key >= VK_PRIOR && key <= VK_DOWN) || key == VK_INSERT || key == VK_DELETE ||
           key == VK_RCONTROL || key == VK_RMENU || key == VK_DIVIDE || key == VK_NUMLOCK ||
           key == VK_SNAPSHOT || key == VK_LWIN || key == VK_RWIN || key == VK_APPS ||
           key == VK_CANCEL || (key >= VK_BROWSER_BACK && key <= VK_LAUNCH_APP2);
}

inline kr_rect virtual_desktop() {
    const int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
    return {x, y, x + GetSystemMetrics(SM_CXVIRTUALSCREEN), y + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
}

// SendInput reparte 65536 valores entre todos los píxeles. Apuntar al centro de
// cada píxel evita caer en el monitor vecino en los bordes compartidos.
inline LONG absolute_axis(uint32_t value, int start, int end, int origin, int limit) {
    if (start == origin && end == limit) return static_cast<LONG>(value);
    const int pixel = start - origin + MulDiv(static_cast<int>(value), end - start - 1, 65535);
    return static_cast<LONG>((static_cast<int64_t>(pixel) * 65536 + 32768) / (limit - origin));
}

// Solo se llama con mensajes validados por el motor. Inyectar también la posición en
// clics y rueda evita que dependan de la última trama de movimiento.
inline UINT build_inputs(const kr_msg_input& m, INPUT (&events)[128],
                         kr_rect area = {0, 0, 1, 1}, kr_rect desktop = {0, 0, 1, 1}) {
    if (m.kind == KR_INPUT_TEXT) {
        WCHAR text[65];
        const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, m.text, -1, text, 65);
        UINT count = 0;
        for (int i = 0; i < n - 1; ++i) {
            INPUT key{};
            key.type = INPUT_KEYBOARD;
            key.ki.wScan = text[i];
            key.ki.dwFlags = KEYEVENTF_UNICODE;
            events[count++] = key;
            key.ki.dwFlags |= KEYEVENTF_KEYUP;
            events[count++] = key;
        }
        return count;
    }
    INPUT e{};
    if (m.kind == KR_INPUT_KEY_DOWN || m.kind == KR_INPUT_KEY_UP) {
        e.type = INPUT_KEYBOARD;
        e.ki.wVk = static_cast<WORD>(m.key);
        e.ki.wScan = static_cast<WORD>(MapVirtualKeyW(m.key, MAPVK_VK_TO_VSC));
        if (extended_key(m.key)) e.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        if (m.kind == KR_INPUT_KEY_UP) e.ki.dwFlags |= KEYEVENTF_KEYUP;
    } else {
        e.type = INPUT_MOUSE;
        if (m.x > 65535 || m.y > 65535 || area.left >= area.right || area.top >= area.bottom ||
            area.left < desktop.left || area.right > desktop.right || area.top < desktop.top ||
            area.bottom > desktop.bottom) return 0;
        e.mi.dx = absolute_axis(m.x, area.left, area.right, desktop.left, desktop.right);
        e.mi.dy = absolute_axis(m.y, area.top, area.bottom, desktop.top, desktop.bottom);
        e.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE | MOUSEEVENTF_VIRTUALDESK;
        if (m.kind == KR_INPUT_WHEEL) {
            e.mi.dwFlags |= MOUSEEVENTF_WHEEL;
            e.mi.mouseData = static_cast<DWORD>(m.wheel);
        } else if (m.kind == KR_INPUT_MOUSE_DOWN || m.kind == KR_INPUT_MOUSE_UP) {
            if (m.button < 1 || m.button > 3) return 0;
            const DWORD down[] = {MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_RIGHTDOWN, MOUSEEVENTF_MIDDLEDOWN};
            const DWORD up[] = {MOUSEEVENTF_LEFTUP, MOUSEEVENTF_RIGHTUP, MOUSEEVENTF_MIDDLEUP};
            e.mi.dwFlags |= (m.kind == KR_INPUT_MOUSE_DOWN ? down : up)[m.button - 1];
        } else if (m.kind != KR_INPUT_MOUSE_MOVE) return 0;
    }
    events[0] = e;
    return 1;
}

struct Pressed {
    bool keys[255]{}, buttons[4]{};
    uint32_t x = 0, y = 0;
    void record(const kr_msg_input& m) {
        if (m.kind <= KR_INPUT_WHEEL) { x = m.x; y = m.y; }
        if (m.kind == KR_INPUT_KEY_DOWN || m.kind == KR_INPUT_KEY_UP) keys[m.key] = m.kind == KR_INPUT_KEY_DOWN;
        if (m.kind == KR_INPUT_MOUSE_DOWN || m.kind == KR_INPUT_MOUSE_UP) buttons[m.button] = m.kind == KR_INPUT_MOUSE_DOWN;
    }
    bool dragging() const { return buttons[1] || buttons[2] || buttons[3]; }
    template<class Send> void release(Send send) {
        kr_msg_input m{};
        m.kind = KR_INPUT_KEY_UP;
        for (unsigned i = 1; i < 255; ++i) if (keys[i]) { m.key = i; send(m); }
        m = {};
        m.kind = KR_INPUT_MOUSE_UP;
        m.x = x;
        m.y = y;
        for (unsigned i = 1; i <= 3; ++i) if (buttons[i]) { m.button = i; send(m); }
        *this = {};
    }
};
