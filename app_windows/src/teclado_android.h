#pragma once

#include "kairos/kairos.h"
#include <windows.h>

// TranslateMessage resuelve la distribución y las teclas muertas. AltGr puede
// incluir un Ctrl sintético. Solo Ctrl sin AltGr convierte el texto en atajo.
inline bool android_send_key(uint32_t key, bool ctrl, bool altGr, uint32_t mappedChar = 0) {
    if (key == 0 || key > 254) return false;
    if (ctrl && !altGr) return true;
    // La distribución activa puede tener otras teclas imprimibles (por ejemplo, ABNT).
    if (mappedChar >= 0x20 && mappedChar != 0x7f) return false;
    const bool text = (key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z') ||
                      key == VK_SPACE || (key >= VK_NUMPAD0 && key <= VK_DIVIDE) ||
                      (key >= VK_OEM_1 && key <= VK_OEM_3) || (key >= VK_OEM_4 && key <= VK_OEM_8) ||
                      key == VK_OEM_102 || key == VK_PACKET || key == VK_PROCESSKEY;
    return !text;
}

template<class Send>
inline void android_navigation(uint32_t key, Send send) {
    if (key != VK_BROWSER_BACK && key != VK_BROWSER_HOME && key != VK_APPS) return;
    kr_msg_input event{};
    event.key = key;
    event.kind = KR_INPUT_KEY_DOWN;
    if (!send(event)) return;
    event.kind = KR_INPUT_KEY_UP;
    send(event);
}

// Un carácter Unicode por trama (1..4 bytes). Un sustituto alto solo vale
// para la unidad inmediatamente siguiente y nunca sobrevive a un cambio de foco.
struct AndroidText {
    WCHAR high = 0;

    bool append(WPARAM unit, bool shortcut, kr_msg_input& event) {
        const WCHAR previous = high;
        high = 0;
        if (shortcut || unit < 0x20 || unit == 0x7f || unit > 0xffff) return false;
        const WCHAR ch = static_cast<WCHAR>(unit);
        if (ch >= 0xd800 && ch <= 0xdbff) {
            high = ch;
            return false;
        }
        const bool low = ch >= 0xdc00 && ch <= 0xdfff;
        if (low && !previous) return false;
        const WCHAR pair[] = {previous, ch};
        event = {};
        const int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, low ? pair : pair + 1,
                                          low ? 2 : 1, event.text, 64, nullptr, nullptr);
        if (!n) return false;
        event.kind = KR_INPUT_TEXT;
        return true;
    }
};
