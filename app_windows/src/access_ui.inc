// Los campos de contraseña son controles de Windows. No se escriben en preferencias.ini.
HWND destinationPassword = nullptr;
HWND g_principal = nullptr;

struct Password {
    char bytes[129]{};  // 128 bytes UTF-8 y el terminador
    int size = 0, characters = 0;
    ~Password() { SecureZeroMemory(bytes, sizeof bytes); }

    bool read(HWND edit) {
        if (!edit || GetWindowTextLengthW(edit) > 128) return false;
        wchar_t value[129]{};
        const int length = GetWindowTextW(edit, value, 129);
        for (int i = 0; i < length; ++i)
            if (value[i] < 0xdc00 || value[i] > 0xdfff) ++characters;
        size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value, length, bytes, 128, nullptr, nullptr);
        SecureZeroMemory(value, sizeof value);
        return !length || size > 0;
    }
};

const wchar_t* saveAccess(HWND dialog, uint32_t code, bool enabled, bool hadAccess) {
    const wchar_t* error = nullptr;
    if (leer_sesion().rol != Rol::Ninguno) {
        error = L"Finalizá la sesión antes de cambiar el acceso.";
    } else if (!enabled) {
        if (hadAccess && !change_access(code, nullptr, "")) error = L"No se pudo desactivar el acceso.";
    } else if (!code || leer_vista().codigo != code) {
        error = L"Verificá el ID del equipo y volvé a abrir Seguridad.";
    } else {
        Password first, second;
        uint8_t proof[32]{};
        if (!first.read(GetDlgItem(dialog, 102)) || !second.read(GetDlgItem(dialog, 103)))
            error = L"El máximo es de 128 bytes en UTF-8.";
        else if (std::any_of(first.bytes, first.bytes + first.size,
                             [](unsigned char c) { return c < 32 || c == 127; }))
            error = L"La contraseña no admite caracteres de control.";
        else if (first.size != second.size || std::memcmp(first.bytes, second.bytes, first.size))
            error = L"Las contraseñas no coinciden.";
        else if (!first.size && load_access(g_config.carpeta, code, proof)) {
            // Conservar la prueba existente.
        } else if (first.characters < 8) error = L"Usá al menos 8 caracteres.";
        else if (kr_access_proof(first.bytes, first.size, code, proof) != KR_OK ||
                 leer_vista().codigo != code || leer_sesion().rol != Rol::Ninguno ||
                 !change_access(code, proof, first.bytes)) error = L"No se pudo guardar el acceso para este ID.";
        SecureZeroMemory(proof, sizeof proof);
    }
    return error;
}

enum class DialogMode { Access, Install, Account };
bool showDialog(DialogMode mode);
RectF homeEye;
HFONT homeFont = nullptr;
int homeSize = 0;

void drawEye(Graphics& g, RectF r, bool shown, bool active) {
    const REAL d = std::min(r.Width, r.Height) * .55f;
    const REAL x = r.X + (r.Width - d) / 2, y = r.Y + r.Height / 2;
    Pen pen(rgb(active ? kAcento : kTenue), std::max(1.4f, d * .075f));
    pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
    for (REAL dy : {-d * .42f, d * .42f})
        g.DrawBezier(&pen, x, y, x + d * .28f, y + dy, x + d * .72f, y + dy, x + d, y);
    g.DrawEllipse(&pen, x + d * .36f, y - d * .14f, d * .28f, d * .28f);
    if (!shown) g.DrawLine(&pen, x + d * .1f, y - d * .4f, x + d * .9f, y + d * .4f);
}

void toggleEye(HWND edit) {
    const bool shown = SendMessageW(edit, EM_GETPASSWORDCHAR, 0, 0) == 0;
    SendMessageW(edit, EM_SETPASSWORDCHAR, shown ? L'•' : 0, 0);
    InvalidateRect(edit, nullptr, TRUE);
    SetFocus(edit);
}

LRESULT editColor(WPARAM wp) {
    HDC dc = reinterpret_cast<HDC>(wp);
    SetTextColor(dc, RGB(230, 244, 255));
    SetBkColor(dc, RGB(4, 12, 26));
    SetDCBrushColor(dc, RGB(4, 12, 26));
    return reinterpret_cast<LRESULT>(GetStockObject(DC_BRUSH));
}

void fieldSurface(Graphics& g, RectF r, bool focus) {
    GraphicsPath path;
    redondeado(path, r.X, r.Y, r.Width, r.Height, std::min(12.f, r.Height * .25f));
    SolidBrush bg(rgb(0x040c1a));
    Pen line(rgb(focus ? kAcento : 0x2c4668), focus ? 1.6f : 1.f);
    g.FillPath(&bg, &path);
    g.DrawPath(&line, &path);
}

HFONT editFont(int size) {
    return CreateFontW(-size, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, L"Segoe UI");
}

void positionEdit(HWND edit, RectF r, REAL right, int size) {
    const int height = std::min(static_cast<int>(r.Height) - 2, size * 3 / 2 + 2);
    const int pad = std::max(6, size * 4 / 5);
    SetWindowPos(edit, nullptr, static_cast<int>(r.X) + pad, static_cast<int>(r.Y + (r.Height - height) / 2),
                 static_cast<int>(r.Width - right) - pad * 2, height, SWP_NOZORDER | SWP_NOACTIVATE | SWP_SHOWWINDOW);
}

WNDPROC oldEdit = nullptr;
LRESULT CALLBACK homeEditProc(HWND edit, UINT msg, WPARAM wp, LPARAM lp) {
    const LRESULT result = CallWindowProcW(oldEdit, edit, msg, wp, lp);
    if ((msg == WM_PAINT || msg == WM_PRINTCLIENT) && !GetWindowTextLengthW(edit) && GetFocus() != edit) {
        HDC dc = msg == WM_PAINT ? GetDC(edit) : reinterpret_cast<HDC>(wp);
        RECT rc{};
        GetClientRect(edit, &rc);
        const auto font = SelectObject(dc, homeFont);
        SetTextColor(dc, RGB(147, 171, 200));
        SetBkMode(dc, TRANSPARENT);
        DrawTextW(dc, L"Contraseña (opcional)", -1, &rc, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS);
        SelectObject(dc, font);
        if (msg == WM_PAINT) ReleaseDC(edit, dc);
    }
    if (msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
        InvalidateRect(edit, nullptr, TRUE);
        InvalidateRect(GetParent(edit), nullptr, FALSE);
    }
    return result;
}
