// Cuadro modal compartido, con controles nativos para teclado, selección y lectores de pantalla.
struct DialogState {
    DialogMode mode;
    uint32_t code;
    bool enabled = false, hadAccess = false;
    const wchar_t* error = nullptr;
    HFONT font = nullptr;
    REAL u = 1;
    RectF fields[2];
    bool remote = false, pending = false;
    SettingsPrompt prompt = SettingsPrompt::None;
    std::wstring* remoteName = nullptr;
    RemoteAccessEdit* remoteAccess = nullptr;  // 055: contraseña para el equipo remoto (no se guarda en este)
    bool chatName = false;                     // 055: el nombre que se edita es el del chat
    std::string* connectPassword = nullptr;    // 056: contraseña para Conectar desde el chat
};

// 055: mismas reglas que saveAccess, pero el resultado se envía al equipo remoto.
const wchar_t* captureRemoteAccess(HWND dialog, DialogState& state) {
    auto& edit = *state.remoteAccess;
    edit.change = edit.remove = false;
    SecureZeroMemory(edit.password, sizeof edit.password);
    if (!state.enabled) {
        edit.change = edit.remove = state.hadAccess;
        return nullptr;
    }
    Password first, second;
    if (!first.read(GetDlgItem(dialog, 102)) || !second.read(GetDlgItem(dialog, 103)))
        return L"El máximo es de 128 bytes en UTF-8.";
    if (std::any_of(first.bytes, first.bytes + first.size, [](unsigned char c) { return c < 32 || c == 127; }))
        return L"La contraseña no admite caracteres de control.";
    if (first.size != second.size || std::memcmp(first.bytes, second.bytes, first.size))
        return L"Las contraseñas no coinciden.";
    if (!first.size && state.hadAccess) return nullptr;  // conservar la del equipo remoto
    if (first.characters < 8) return L"Usá al menos 8 caracteres.";
    std::memcpy(edit.password, first.bytes, first.size);
    edit.change = true;
    return nullptr;
}

HWND passwordDialog = nullptr;

void clearRemoteField(HWND window, int id) {
    HWND edit = GetDlgItem(window, id);
    SendMessageW(edit, EM_SETPASSWORDCHAR, L'•', 0);
    SetWindowTextW(edit, L"");
    SendMessageW(edit, EM_EMPTYUNDOBUFFER, 0, 0);
    InvalidateRect(GetDlgItem(window, id + 2), nullptr, FALSE);
}

void finishPasswordRequest(DeviceResult& result, const wchar_t* error) {
    HWND window = passwordDialog;
    if (!window) return;
    auto& state = *reinterpret_cast<DialogState*>(GetWindowLongPtrW(window, DWLP_USER));
    if (state.code != result.code || !state.pending) return;
    state.pending = false;
    state.error = error;
    EnableWindow(GetDlgItem(window, IDOK), TRUE);
    EnableWindow(GetDlgItem(window, 103), TRUE);
    EnableWindow(GetDlgItem(window, 105), TRUE);
    EnableWindow(GetDlgItem(window, 104), TRUE);
    if (!error && result.action == DeviceAction::Save) {
        EndDialog(window, IDOK);
        return;
    }
    if (!error) {
        wchar_t value[129]{};
        if (*result.reply.password && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                result.reply.password, -1, value, 129)) {
            SetDlgItemTextW(window, 102, value);
            toggleEye(GetDlgItem(window, 102));
        } else state.error = L"No hay contraseña guardada para este equipo.";
        SecureZeroMemory(value, sizeof value);
        InvalidateRect(GetDlgItem(window, 104), nullptr, FALSE);
    }
    InvalidateRect(window, nullptr, FALSE);
}

void updateFields(HWND dialog, DialogState& state) {
    for (int id = 102; id <= 105; ++id) {
        HWND control = GetDlgItem(dialog, id);
        const bool show = state.mode != DialogMode::Install && (id != 104 || state.mode == DialogMode::Access);
        ShowWindow(control, show ? SW_SHOWNA : SW_HIDE);
        EnableWindow(control, state.mode != DialogMode::Access || state.enabled);
    }
    InvalidateRect(dialog, nullptr, FALSE);
    InvalidateRect(GetDlgItem(dialog, 101), nullptr, FALSE);
}

void layoutDialog(HWND dialog, DialogState& state, REAL dpi) {
    const bool install = state.mode == DialogMode::Install, account = state.mode == DialogMode::Account;
    MONITORINFO monitor{};
    monitor.cbSize = sizeof monitor;
    GetMonitorInfoW(MonitorFromWindow(g_principal, MONITOR_DEFAULTTONEAREST), &monitor);
    const RECT area = monitor.rcWork;
    const int aw = area.right - area.left, ah = area.bottom - area.top;
    const bool name = state.prompt == SettingsPrompt::Name, leave = state.prompt == SettingsPrompt::Leave;
    const REAL designHeight = leave ? 192.f : name ? 270.f : install ? 266.f : account ? 363.f : state.remote ? 418.f : 458.f;
    const REAL u = state.u = std::min({dpi, (aw - 12) / 500.f, (ah - 12) / designHeight});
    const int w = static_cast<int>(500 * u), h = static_cast<int>(designHeight * u);
    SetWindowPos(dialog, nullptr, area.left + (aw - w) / 2, area.top + (ah - h) / 2, w, h, SWP_NOZORDER);
    const int radius = static_cast<int>(32 * u);
    HRGN region = CreateRoundRectRgn(0, 0, w + 1, h + 1, radius, radius);
    if (!SetWindowRgn(dialog, region, TRUE)) DeleteObject(region);
    auto place = [&](int id, REAL x, REAL y, REAL width, REAL height) {
        MoveWindow(GetDlgItem(dialog, id), static_cast<int>(x * u), static_cast<int>(y * u),
                   static_cast<int>(width * u), static_cast<int>(height * u), TRUE);
    };
    place(IDOK, 267, designHeight - 68, 205, 42);
    place(IDCANCEL, 28, designHeight - 68, 205, 42);
    if (leave || name) {
        for (int id = 101; id <= 105; ++id) ShowWindow(GetDlgItem(dialog, id), SW_HIDE);
        if (leave) {
            place(IDCANCEL, 28, 124, 138, 42);
            place(101, 181, 124, 138, 42);
            place(IDOK, 334, 124, 138, 42);
            ShowWindow(GetDlgItem(dialog, 101), SW_SHOWNA);
        } else {
            HWND edit = GetDlgItem(dialog, 102);
            const int size = static_cast<int>(16 * u);
            state.font = editFont(size);
            state.fields[0] = RectF(28 * u, 98 * u, 444 * u, 44 * u);
            SetWindowLongPtrW(edit, GWL_EXSTYLE, GetWindowLongPtrW(edit, GWL_EXSTYLE) & ~WS_EX_CLIENTEDGE);
            SendMessageW(edit, EM_SETPASSWORDCHAR, 0, 0);
            SendMessageW(edit, EM_SETLIMITTEXT, 130, 0);
            SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(state.font), TRUE);
            SetWindowTextW(edit, (state.remoteName ? *state.remoteName : draftName).c_str());
            if (state.connectPassword) SendMessageW(edit, EM_SETPASSWORDCHAR, L'•', 0);  // 056
            SendMessageW(edit, EM_SETSEL, 0, -1);
            positionEdit(edit, state.fields[0], 0, size);
        }
        return;
    }
    place(101, 421, install ? 126.f : 102.f, 48, 24);
    if (account || state.remote) ShowWindow(GetDlgItem(dialog, 101), SW_HIDE);
    if (state.remote) SendDlgItemMessageW(dialog, 102, EM_SETREADONLY, TRUE, 0);
    if (!install) {
        const int size = static_cast<int>(16 * u);
        state.font = editFont(size);
        for (int i = 0; i < 2; ++i) {
            const REAL y = (account ? 110.f : 164.f) + 82 * i;
            const bool plain = account && i == 0;
            HWND edit = GetDlgItem(dialog, 102 + i);
            state.fields[i] = RectF(28 * u, y * u, 444 * u, 44 * u);
            SetWindowLongPtrW(edit, GWL_EXSTYLE, GetWindowLongPtrW(edit, GWL_EXSTYLE) & ~WS_EX_CLIENTEDGE);
            SendMessageW(edit, EM_SETLIMITTEXT, account ? 301 : 129, 0);
            SendMessageW(edit, EM_SETPASSWORDCHAR, plain ? 0 : L'•', 0);
            SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(state.font), TRUE);
            positionEdit(edit, state.fields[i], plain ? 0.f : 48 * u, size);
            place(104 + i, 426, y + 4, 36, 36);
        }
    }
    updateFields(dialog, state);
}

void paintDialog(HDC dc, REAL w, REAL h, const DialogState& state) {
    Graphics g(dc);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    const REAL u = state.u;
    const bool install = state.mode == DialogMode::Install, account = state.mode == DialogMode::Account;
    g.Clear(rgb(kFondo));
    tarjetaVidrio(g, RectF(.5f, .5f, w - 1, h - 1), 16 * u, accent(), true);
    auto line = [&](REAL y, REAL height, REAL size, const wchar_t* t, uint32_t color, bool bold = false, REAL width = 444) {
        texto(g, t, L"Segoe UI", bold ? FontStyleBold : FontStyleRegular, size * u, color,
              RectF(28 * u, y * u, width * u, height * u), StringAlignmentNear);
    };
    if (state.prompt == SettingsPrompt::Leave) {
        line(16, 40, 22, L"¿Aplicar los cambios?", kTexto, true);
        line(58, 46, 15, L"Si descartás los cambios, se mantendrán los ajustes anteriores.", kTenue);
        return;
    }
    if (state.prompt == SettingsPrompt::Name) {
        line(16, 40, 22, state.connectPassword ? L"Contraseña de acceso" : state.chatName ? L"Nombre en el chat" :
             state.remoteName ? L"Nombre del equipo remoto" : L"Nombre de este equipo", kTexto, true);
        line(53, 32, 14, state.connectPassword ? (L"El equipo " + formatear_codigo(state.code) +
             L" tiene acceso con contraseña.").c_str() : state.chatName ? L"Así te verán quienes reciban tus mensajes." :
             L"Así te identificarán en el panel y al conectarte.", kTenue);
        fieldSurface(g, state.fields[0], GetFocus() == GetDlgItem(GetActiveWindow(), 102));
        line(148, 46, 14, state.error ? state.error : state.connectPassword ?
             L"Dejala vacía para pedir que el cliente acepte la conexión." : state.chatName ?
             L"Hasta 64 caracteres. Dejalo vacío para usar el nombre del equipo." :
             L"Hasta 64 caracteres. Dejalo vacío para usar el nombre de Windows.", state.error ? 0xff91a5 : kTenue);
        return;
    }
    line(16, 40, install ? 19.f : 22.f, install ? L"¿Instalar Kairos Remote en este equipo?" :
         state.remote ? L"Contraseña de Mis equipos" : account ? L"Iniciar sesión" :
         state.remoteAccess ? L"Acceso del equipo remoto" : L"Acceso sin confirmación", kTexto, true);
    if (install) {
        line(56, 56, 14, L"Accedé desde el menú Inicio con el mismo ID. La instalación es solo para tu usuario de Windows.", kTenue);
        line(120, 36, 15, L"No volver a preguntar", kTexto, true, 380);
    } else {
        if (state.remote) {
            line(51, 32, 16, (L"ID " + formatear_codigo(state.code)).c_str(), accent(), true);
            line(85, 42, 14, L"El ojo consulta la clave del panel. Guardar no cambia la contraseña configurada en el equipo remoto.", kTenue);
        } else if (account) line(51, 28, 14, L"Vinculá este equipo a tu cuenta del panel.", kTenue);
        else {
            line(48, 46, 14, L"Quien conozca la contraseña podrá ver y controlar el equipo y compartir el portapapeles.", kTenue);
            line(96, 36, 15, L"Permitir acceso con contraseña", kTexto, true, 380);
        }
        for (int i = 0; i < 2; ++i) {
            const wchar_t* label = state.remote ? (i ? L"Nueva contraseña" : L"Contraseña guardada") :
                                    account ? (i ? L"Contraseña del panel" : L"Usuario") :
                                             (i ? L"Confirmar contraseña" : L"Contraseña de acceso");
            line(state.fields[i].Y / u - 28, 26, 13, label, state.enabled || account ? kTexto : kTenue, true);
            fieldSurface(g, state.fields[i], GetFocus() == GetDlgItem(GetActiveWindow(), 102 + i));
        }
    }
    const wchar_t* hint = state.pending ? L"Consultando al panel…" :
        state.remote ? L"Guardá el campo vacío para borrar la contraseña del panel." :
        account ? L"La contraseña no se guarda en el equipo." : install ? L"" :
        !state.enabled ? L"Cada solicitud requerirá tu autorización." :
        state.hadAccess ? L"Dejá ambos campos vacíos para conservar la contraseña." : L"Mínimo 8 caracteres. Máximo 128 bytes en UTF-8.";
    if (!state.remote && !account && !install) {
        line(295, 40, 13.5f, state.error ? state.error : hint, state.error ? 0xff91a5 : kTenue);
        line(335, 44, 13.5f, L"Se guarda cifrada en el panel de Kairos Remote para el personal autorizado.", kTenue);
    } else line(h / u - 119, 46, 13.5f, state.error ? state.error : hint, state.error ? 0xff91a5 : kTenue);
}

bool submitDialog(HWND window, DialogState& state) {
    if (state.prompt == SettingsPrompt::Leave) return true;
    if (state.prompt == SettingsPrompt::Name && state.connectPassword) {
        Password password;
        if (!password.read(GetDlgItem(window, 102))) { state.error = L"El máximo es de 128 bytes en UTF-8."; return false; }
        state.connectPassword->assign(password.bytes, password.size);
        return true;
    }
    if (state.prompt == SettingsPrompt::Name) {
        wchar_t raw[131]{};
        GetDlgItemTextW(window, 102, raw, 131);
        std::wstring name(raw);
        if (!normalizeDeviceName(name)) {
            state.error = L"Usá texto válido sin caracteres de control.";
            return false;
        }
        if (state.remoteName) *state.remoteName = name;
        else draftName = name;
        return true;
    }
    if (state.remote) {
        if (state.pending) return false;
        Password password;
        if (!password.read(GetDlgItem(window, 103))) state.error = L"El máximo es de 128 bytes en UTF-8.";
        else if (std::any_of(password.bytes, password.bytes + password.size,
                 [](unsigned char c) { return c < 32 || c == 127; }))
            state.error = L"La contraseña no admite caracteres de control.";
        else if (!password.size && kairosAsk(window, L"Borrar la contraseña",
                 L"¿Borrar la contraseña guardada en el panel para este equipo?", {L"Cancelar", L"Borrar"}, true) != 1)
            return false;
        else {
            char value[129]{};
            std::memcpy(value, password.bytes, password.size);
            state.pending = requestDevices(DeviceAction::Save, state.code, value);
            SecureZeroMemory(value, sizeof value);
            if (!state.pending) state.error = L"No se pudo solicitar el cambio al panel.";
            else {
                clearRemoteField(window, 102);
                clearRemoteField(window, 103);
            }
        }
        return false;  // el trabajador confirma el guardado
    }
    if (state.mode == DialogMode::Install) {
        if (!installation::install()) state.error = L"No se pudo instalar. Verificá la carpeta de usuario.";
        else isInstalled = true;
    } else if (state.mode == DialogMode::Access) {
        state.error = state.remoteAccess ? captureRemoteAccess(window, state)
                                         : saveAccess(window, state.code, state.enabled, state.hadAccess);
    } else {
        wchar_t raw[302]{};
        char user[601]{}, password[513]{};
        auto read = [&](int id, char* dest, int capacity) {
            GetDlgItemTextW(window, id, raw, 302);
            const int n = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, raw, -1, dest, capacity, nullptr, nullptr);
            SecureZeroMemory(raw, sizeof raw);
            return n > 1;
        };
        if (!read(102, user, sizeof user) || !read(103, password, sizeof password))
            state.error = L"Ingresá el usuario y la contraseña del panel.";
        else if (!change_account(user, password)) state.error = L"Verificá la conexión segura con el panel.";
        SecureZeroMemory(password, sizeof password);
    }
    return !state.error;
}

INT_PTR CALLBACK dialogProc(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrW(window, DWLP_USER, lp);
        auto& state = *reinterpret_cast<DialogState*>(lp);
        const bool install = state.mode == DialogMode::Install;
        if (state.prompt != SettingsPrompt::None) {
            const bool name = state.prompt == SettingsPrompt::Name;
            SetWindowTextW(window, state.connectPassword ? L"Contraseña de acceso" : state.chatName ? L"Nombre en el chat" :
                           state.remoteName ? L"Nombre del equipo remoto" : name ? L"Nombre de este equipo" : L"¿Aplicar los cambios?");
            if (state.connectPassword) {
                SetDlgItemTextW(window, IDOK, L"Conectar");
                SetDlgItemTextW(window, 101, L"Cancelar");
            }
            SetDlgItemTextW(window, IDOK, name ? L"Aceptar" : L"Aplicar");
            SetDlgItemTextW(window, 101, L"Descartar");
            layoutDialog(window, state, escalaDe(g_principal));
            SetFocus(GetDlgItem(window, name ? 102 : IDCANCEL));
            return FALSE;
        }
        if (state.remote) passwordDialog = window;
        SetWindowTextW(window, state.remote ? L"Contraseña de Mis equipos" : install ? L"Instalar Kairos Remote" :
                       state.mode == DialogMode::Account ? L"Iniciar sesión" : L"Acceso sin confirmación");
        SetDlgItemTextW(window, IDOK, install ? L"Instalar" : state.mode == DialogMode::Account ? L"Iniciar sesión" : L"Guardar");
        SetDlgItemTextW(window, IDCANCEL, install ? L"Ahora no" : L"Cancelar");
        SetDlgItemTextW(window, 101, install ? L"No volver a preguntar" : L"Permitir acceso con contraseña");
        layoutDialog(window, state, escalaDe(g_principal));
        SetFocus(GetDlgItem(window, state.remote ? 103 : install ? IDCANCEL : state.mode == DialogMode::Account ? 102 : 101));
        return FALSE;
    }
    auto* state = reinterpret_cast<DialogState*>(GetWindowLongPtrW(window, DWLP_USER));
    if (!state) return FALSE;
    if (msg == WM_DESTROY && state->remote) {
        clearRemoteField(window, 102);
        clearRemoteField(window, 103);
        passwordDialog = nullptr;
        if (state->pending) cancelDevices();
    }
    if (msg == WM_ERASEBKGND) return TRUE;
    if (msg == WM_CTLCOLOREDIT || msg == WM_CTLCOLORSTATIC) return editColor(wp);
    if (msg == WM_PAINT) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(window, &ps);
        pintarCon(window, dc, [&](HDC mem, REAL w, REAL h) { paintDialog(mem, w, h, *state); });
        EndPaint(window, &ps);
        return TRUE;
    }
    if (msg == WM_DRAWITEM) {
        auto& item = *reinterpret_cast<DRAWITEMSTRUCT*>(lp);
        Graphics g(item.hDC);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        const bool focus = (item.itemState & (ODS_FOCUS | ODS_SELECTED)) != 0;
        RectF box(0, 0, static_cast<REAL>(item.rcItem.right), static_cast<REAL>(item.rcItem.bottom));
        g.Clear(rgb(wp == 104 || wp == 105 ? 0x040c1a : kTarjeta));
        box.Inflate(-1.f, -1.f);
        if (wp == 101 && state->prompt != SettingsPrompt::Leave) drawSwitch(g, box, state->enabled);
        else if (wp == 104 || wp == 105)
            drawEye(g, box, !SendDlgItemMessageW(window, static_cast<int>(wp) - 2, EM_GETPASSWORDCHAR, 0, 0), focus);
        else {
            wchar_t text[64]{};
            GetWindowTextW(item.hwndItem, text, 64);
            const bool cancel = wp == IDCANCEL && state->prompt != SettingsPrompt::None;
            botonMarca(g, box, text, wp == IDOK ? IcoCheck : cancel ? IcoBack : IcoCruz,
                       wp == IDOK, focus, 15 * state->u);
        }
        return TRUE;
    }
    if (msg == WM_CLOSE) { EndDialog(window, IDCANCEL); return TRUE; }
    if (msg != WM_COMMAND) return FALSE;
    const int id = LOWORD(wp);
    if (id == 102 || id == 103) {
        if (HIWORD(wp) == EN_SETFOCUS || HIWORD(wp) == EN_KILLFOCUS) InvalidateRect(window, nullptr, FALSE);
        return FALSE;
    }
    if (HIWORD(wp) != BN_CLICKED) return FALSE;
    state->error = nullptr;
    if (id == 101 && state->prompt == SettingsPrompt::Leave) {
        EndDialog(window, IDNO);
        return TRUE;
    } else if (id == 101) {
        state->enabled = !state->enabled;
        updateFields(window, *state);
    } else if (id == 104 && state->remote) {
        if (GetWindowTextLengthW(GetDlgItem(window, 102))) clearRemoteField(window, 102);
        else if (!state->pending) {
            state->pending = requestDevices(DeviceAction::Reveal, state->code);
            if (!state->pending) state->error = L"No se pudo consultar al panel.";
        }
        InvalidateRect(window, nullptr, FALSE);
    } else if (id == 104 || id == 105) {
        toggleEye(GetDlgItem(window, id - 2));
        InvalidateRect(GetDlgItem(window, id), nullptr, FALSE);
    } else if (id == IDCANCEL) {
        if (state->mode == DialogMode::Install && state->enabled &&
            !WritePrivateProfileStringW(L"Kairos", L"skipInstall", L"1", preferences.c_str()))
            state->error = L"No se pudo guardar la preferencia.";
        else EndDialog(window, IDCANCEL);
    } else if (id == IDOK && submitDialog(window, *state)) EndDialog(window, IDOK);
    if (state->remote && state->pending) {
        EnableWindow(GetDlgItem(window, 103), FALSE);
        EnableWindow(GetDlgItem(window, 105), FALSE);
        EnableWindow(GetDlgItem(window, IDOK), FALSE);
        EnableWindow(GetDlgItem(window, 104), FALSE);
        InvalidateRect(window, nullptr, FALSE);
    }
    if (state->error) InvalidateRect(window, nullptr, FALSE);
    return TRUE;
}

bool askConnectPassword(uint32_t code, std::string& password) {
    DialogState state{DialogMode::Access, code};
    state.prompt = SettingsPrompt::Name;
    std::wstring unused;
    state.remoteName = &unused;
    state.connectPassword = &password;
    const INT_PTR result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(100), g_principal,
                                           dialogProc, reinterpret_cast<LPARAM>(&state));
    if (state.font) DeleteObject(state.font);
    return result == IDOK;
}

bool editChatName() {
    DialogState state{DialogMode::Access, 0};
    state.prompt = SettingsPrompt::Name;
    state.remoteName = &draftChatName;
    state.chatName = true;
    const INT_PTR result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(100), g_principal,
                                           dialogProc, reinterpret_cast<LPARAM>(&state));
    if (state.font) DeleteObject(state.font);
    if (g_principal) InvalidateRect(g_principal, nullptr, FALSE);
    return result == IDOK;
}

bool editRemoteAccess(bool configured, RemoteAccessEdit& edit) {
    DialogState state{DialogMode::Access, 0};
    state.enabled = state.hadAccess = configured;
    state.remoteAccess = &edit;
    const INT_PTR result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(100), g_principal,
                                           dialogProc, reinterpret_cast<LPARAM>(&state));
    if (state.font) DeleteObject(state.font);
    return result == IDOK;
}

bool editRemoteName(std::wstring& value) {
    DialogState state{DialogMode::Access, 0};
    state.prompt = SettingsPrompt::Name;
    state.remoteName = &value;
    const INT_PTR result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(100), g_principal,
                                           dialogProc, reinterpret_cast<LPARAM>(&state));
    if (state.font) DeleteObject(state.font);
    return result == IDOK;
}

INT_PTR showSettingsPrompt(SettingsPrompt prompt) {
    DialogState state{DialogMode::Access, 0};
    state.prompt = prompt;
    const INT_PTR result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(100), g_principal,
                                           dialogProc, reinterpret_cast<LPARAM>(&state));
    if (state.font) DeleteObject(state.font);
    if (result == -1) settingsMessage = L"No se pudo abrir el cuadro.";
    return result;
}

bool showDialog(DialogMode mode) {
    DialogState state{mode, leer_vista().codigo};
    if (mode == DialogMode::Access) {
        uint8_t proof[32]{};
        state.enabled = state.hadAccess = load_access(g_config.carpeta, state.code, proof);
        SecureZeroMemory(proof, sizeof proof);
    }
    const INT_PTR result = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(100), g_principal,
                                           dialogProc, reinterpret_cast<LPARAM>(&state));
    if (state.font) DeleteObject(state.font);
    if (result == -1) settingsMessage = L"No se pudo abrir el cuadro.";
    return result == IDOK;
}
