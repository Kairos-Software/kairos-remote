// Solo se observa texto modificado durante la sesión autorizada. El número de secuencia
// identifica nuestra propia escritura aunque el aviso de Windows llegue más tarde.
struct ClipboardState {
    bool listening = false, writing = false;
    uint32_t generation = 0;
    DWORD sequence = 0;
    unsigned retries = 0;
    std::string pending;
} clip;

void watchClipboard(HWND hwnd, const EstadoSesion& s) {
    if (clip.listening && (!clipboard_allowed(s) || s.generation != clip.generation)) {
        RemoveClipboardFormatListener(hwnd);
        KillTimer(hwnd, 2);
        clip = {};
    }
    if (!clip.listening && clipboard_allowed(s)) {
        clip.generation = s.generation;
        clip.sequence = GetClipboardSequenceNumber();
        clip.listening = AddClipboardFormatListener(hwnd) != FALSE;
    }
}

void syncClipboard(HWND hwnd) {
    KillTimer(hwnd, 2);
    const EstadoSesion s = leer_sesion();
    if (!clip.listening || clip.generation != s.generation || !clipboard_allowed(s)) return;
    if (!clip.writing && GetClipboardSequenceNumber() == clip.sequence) return;
    if (!OpenClipboard(hwnd)) {
        if (++clip.retries <= 10) SetTimer(hwnd, 2, 25, nullptr);
        else { clip.writing = false; clip.pending.clear(); }
        return;
    }
    if (clip.writing) {
        const auto& text = clip.pending;
        const int size = static_cast<int>(text.size());
        const int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, nullptr, 0);
        if ((!size || n > 0) && text.find('\0') == std::string::npos) {
            HGLOBAL data = GlobalAlloc(GMEM_MOVEABLE | GMEM_ZEROINIT, (static_cast<size_t>(n) + 1) * sizeof(wchar_t));
            auto* p = data ? static_cast<wchar_t*>(GlobalLock(data)) : nullptr;
            if (p) {
                const bool ok = !size || MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text.data(), size, p, n) == n;
                GlobalUnlock(data);
                if (ok && EmptyClipboard() && SetClipboardData(CF_UNICODETEXT, data)) data = nullptr;
            }
            if (data) GlobalFree(data);
        }
        clip.pending.clear();
        clip.writing = false;
    } else if (IsClipboardFormatAvailable(CF_UNICODETEXT)) {
        HANDLE data = GetClipboardData(CF_UNICODETEXT);
        const auto* p = data ? static_cast<const wchar_t*>(GlobalLock(data)) : nullptr;
        if (p) {
            const size_t max = std::min<size_t>(GlobalSize(data) / sizeof(wchar_t), KR_MAX_CLIPBOARD_TEXT + 1);
            const size_t length = wcsnlen(p, max);
            if (length < max) {
                const int n = static_cast<int>(length);
                const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, p, n, nullptr, 0, nullptr, nullptr);
                if (!length || (size > 0 && static_cast<unsigned>(size) <= KR_MAX_CLIPBOARD_TEXT)) {
                    std::string bytes(static_cast<size_t>(size), '\0');
                    if (!n || WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, p, n, &bytes[0], size,
                                                  nullptr, nullptr) == size) send_clipboard(bytes, s.generation);
                }
            }
            GlobalUnlock(data);
        }
    }
    clip.sequence = GetClipboardSequenceNumber();
    CloseClipboard();
}

void receiveClipboard(HWND hwnd) {
    const EstadoSesion s = leer_sesion();
    watchClipboard(hwnd, s);
    if (take_clipboard(clip.pending, s.generation)) {
        clip.writing = true;
        clip.retries = 0;
        syncClipboard(hwnd);
    }
}
