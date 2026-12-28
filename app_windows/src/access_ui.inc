// Los campos de contraseña son controles de Windows. No se escriben en preferencias.ini.
HWND destinationPassword = nullptr;
HWND g_principal = nullptr;

struct Password {
    char bytes[128]{};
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

INT_PTR CALLBACK accessDialog(HWND dialog, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrW(dialog, DWLP_USER, lp);
        uint8_t proof[32]{};
        const bool enabled = load_access(g_config.carpeta, static_cast<uint32_t>(lp), proof);
        SecureZeroMemory(proof, sizeof proof);
        CheckDlgButton(dialog, 101, enabled ? BST_CHECKED : BST_UNCHECKED);
        for (int i = 102; i <= 103; ++i) {
            SendDlgItemMessageW(dialog, i, EM_SETLIMITTEXT, 129, 0);
            EnableWindow(GetDlgItem(dialog, i), enabled);
        }
        if (enabled) SetDlgItemTextW(dialog, 104, L"Dejá ambos campos vacíos para conservar la contraseña actual.");
        return TRUE;
    }
    if (msg != WM_COMMAND) return FALSE;
    if (LOWORD(wp) == IDCANCEL) { EndDialog(dialog, IDCANCEL); return TRUE; }
    const bool enabled = IsDlgButtonChecked(dialog, 101) == BST_CHECKED;
    if (LOWORD(wp) == 101) {
        for (int i = 102; i <= 103; ++i) EnableWindow(GetDlgItem(dialog, i), enabled);
        return TRUE;
    }
    if (LOWORD(wp) != IDOK) return FALSE;
    const uint32_t code = static_cast<uint32_t>(GetWindowLongPtrW(dialog, DWLP_USER));
    const wchar_t* error = nullptr;
    if (leer_sesion().rol != Rol::Ninguno) {
        error = L"Finalizá la sesión antes de cambiar el acceso.";
    } else if (!enabled) {
        if (!remove_access(g_config.carpeta)) error = L"No se pudo borrar la prueba de acceso.";
    } else if (!code || leer_vista().codigo != code) {
        error = L"Verificá el ID del equipo y volvé a abrir Seguridad.";
    } else {
        Password first, second;
        uint8_t proof[32]{};
        if (!first.read(GetDlgItem(dialog, 102)) || !second.read(GetDlgItem(dialog, 103)))
            error = L"El máximo es de 128 bytes en UTF-8.";
        else if (first.size != second.size || std::memcmp(first.bytes, second.bytes, first.size))
            error = L"Las contraseñas no coinciden.";
        else if (!first.size && load_access(g_config.carpeta, code, proof)) {
            // Conservar la prueba existente.
        } else if (first.characters < 8) error = L"Usá al menos 8 caracteres.";
        else if (kr_access_proof(first.bytes, first.size, code, proof) != KR_OK ||
                 leer_vista().codigo != code || leer_sesion().rol != Rol::Ninguno ||
                 !save_access(g_config.carpeta, code, proof)) error = L"No se pudo guardar el acceso para este ID.";
        SecureZeroMemory(proof, sizeof proof);
    }
    if (error) SetDlgItemTextW(dialog, 104, error);
    else EndDialog(dialog, IDOK);
    return TRUE;
}
