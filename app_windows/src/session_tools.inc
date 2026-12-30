// Herramientas de la sesión. Solo se accede a las ventanas desde el hilo de interfaz.
HWND chatWindow = nullptr, progressWindow = nullptr;
uint32_t toolsGeneration = 0;
bool chatDocked = false;
transfer::Progress transfers[2];
RectF chatButton, filesButton, shareChat, shareFiles, allowFiles;
bool grantFiles = false;
constexpr uint32_t kChat = 3, kFiles = 4;

void offerFiles(HWND owner, uint32_t generation, std::vector<std::wstring> paths) {
    if (!send_files(std::move(paths), generation))
        MessageBoxW(owner, L"No se pudo iniciar el envío. Verificá el permiso y que no haya otro envío en curso.",
                    L"Archivos", MB_ICONINFORMATION);
}

void selectFiles(HWND owner, uint32_t generation) {
    std::vector<wchar_t> buffer(65536);
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof dialog;
    dialog.hwndOwner = owner;
    dialog.lpstrTitle = L"Enviar archivos";
    dialog.lpstrFilter = L"Todos los archivos\0*.*\0";
    dialog.lpstrFile = buffer.data();
    dialog.nMaxFile = static_cast<DWORD>(buffer.size());
    dialog.Flags = OFN_EXPLORER | OFN_ALLOWMULTISELECT | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR |
                   OFN_PATHMUSTEXIST | OFN_DONTADDTORECENT | OFN_NODEREFERENCELINKS;
    if (!GetOpenFileNameW(&dialog)) {
        if (CommDlgExtendedError()) MessageBoxW(owner, L"No se pudo leer la selección.", L"Archivos", MB_ICONERROR);
        return;
    }
    const std::wstring first(buffer.data());
    const wchar_t* name = buffer.data() + first.size() + 1;
    std::vector<std::wstring> paths;
    if (!*name) paths.push_back(first);
    else for (; *name; name += std::wcslen(name) + 1) paths.push_back(first + L"\\" + name);
    offerFiles(owner, generation, std::move(paths));
}

void droppedFiles(HWND owner, HDROP drop) {
    const UINT count = DragQueryFileW(drop, 0xffffffff, nullptr, 0);
    std::vector<std::wstring> paths;
    if (count <= transfer::maxEntries) for (UINT i = 0; i < count; ++i) {
        wchar_t path[MAX_PATH];
        if (DragQueryFileW(drop, i, nullptr, 0) >= MAX_PATH || !DragQueryFileW(drop, i, path, MAX_PATH)) {
            paths.clear();
            break;
        }
        paths.emplace_back(path);
    }
    DragFinish(drop);
    offerFiles(owner, viewerGeneration, std::move(paths));
}

void appendChat(HWND hwnd, const std::wstring& line) {
    HWND history = GetDlgItem(hwnd, 201);
    if (GetWindowTextLengthW(history) > 55000) {
        // Conservar los mensajes recientes, recortando al comienzo de una línea.
        const LRESULT first = SendMessageW(history, EM_LINEFROMCHAR, 20000, 0);
        const LRESULT cut = SendMessageW(history, EM_LINEINDEX, first + 1, 0);
        SendMessageW(history, EM_SETSEL, 0, cut);
        SendMessageW(history, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(L""));
    }
    SendMessageW(history, EM_SETSEL, static_cast<WPARAM>(-1), -1);
    SendMessageW(history, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>((line + L"\r\n").c_str()));
    SendMessageW(history, EM_SCROLLCARET, 0, 0);
}

int chatWidth(int width) {
    if (!chatWindow || !chatDocked || !IsWindowVisible(chatWindow)) return 0;
    return std::min(width, static_cast<int>(340 * escalaDe(g_visor)));
}

void positionChat() {
    if (!g_visor || !chatDocked || !chatWindow) return;
    RECT area{};
    GetClientRect(g_visor, &area);
    const int width = chatWidth(area.right);
    const int top = static_cast<int>(52 * escalaDe(g_visor));
    if (width) MoveWindow(chatWindow, area.right - width, top, width, std::max(1, static_cast<int>(area.bottom) - top), TRUE);
    InvalidateRect(g_visor, nullptr, FALSE);
}

INT_PTR CALLBACK chatProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SendDlgItemMessageW(hwnd, 202, EM_SETLIMITTEXT, 2000, 0);
        SendDlgItemMessageW(hwnd, 201, EM_SETLIMITTEXT, 64000, 0);
        return TRUE;
    }
    if (msg == WM_SIZE && chatDocked) {
        const int w = LOWORD(lp), h = HIWORD(lp), u = static_cast<int>(8 * escalaDe(hwnd));
        const int bottom = std::max(0, h - 10 * u);
        MoveWindow(GetDlgItem(hwnd, 201), u, u, std::max(1, w - 2 * u), std::max(1, bottom - 2 * u), TRUE);
        MoveWindow(GetDlgItem(hwnd, 202), u, bottom, std::max(1, w - 2 * u), 4 * u, TRUE);
        MoveWindow(GetDlgItem(hwnd, IDCANCEL), u, bottom + 5 * u, (w - 3 * u) / 2, 4 * u, TRUE);
        MoveWindow(GetDlgItem(hwnd, IDOK), (w + u) / 2, bottom + 5 * u, (w - 3 * u) / 2, 4 * u, TRUE);
        return TRUE;
    }
    if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL)) {
        ShowWindow(hwnd, SW_HIDE);
        if (chatDocked) { positionChat(); SetFocus(g_visor); }
        return TRUE;
    }
    if (msg == WM_COMMAND && LOWORD(wp) == IDOK) {
        wchar_t text[2001]{};
        if (GetDlgItemTextW(hwnd, 202, text, 2001)) {
            if (send_chat(utf8(text), toolsGeneration)) {
                appendChat(hwnd, std::wstring(L"Yo · ") + text);
                SetDlgItemTextW(hwnd, 202, L"");
            } else MessageBeep(MB_ICONWARNING);
        }
        SetFocus(GetDlgItem(hwnd, 202));
        return TRUE;
    }
    return FALSE;
}

void showChat(bool incoming) {
    const auto state = leer_sesion();
    if (!chat_allowed(state) || toolsGeneration != state.generation) return;
    if (!chatWindow) {
        chatDocked = state.rol == Rol::Viendo;
        if (chatDocked && !g_visor) return;
        chatWindow = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(200),
                                        chatDocked ? g_visor : nullptr, chatProc, 0);
        if (!chatWindow) return;
        if (chatDocked) {
            SetWindowLongPtrW(chatWindow, GWL_STYLE, WS_CHILD | WS_CLIPCHILDREN | DS_CONTROL);
            SetParent(chatWindow, g_visor);
            SetWindowPos(chatWindow, HWND_TOP, 0, 0, 0, 0, SWP_NOACTIVATE | SWP_FRAMECHANGED);
        }
    } else if (!incoming && IsWindowVisible(chatWindow) && !IsIconic(chatWindow)) {
        SendMessageW(chatWindow, WM_CLOSE, 0, 0);
        return;
    }
    if (IsIconic(chatWindow)) ShowWindow(chatWindow, SW_RESTORE);
    else ShowWindow(chatWindow, incoming ? SW_SHOWNOACTIVATE : SW_SHOW);
    positionChat();
    if (incoming) {
        FLASHWINFO flash = {sizeof flash, chatDocked ? g_visor : chatWindow, FLASHW_TRAY, 4, 0};
        FlashWindowEx(&flash);
    } else SetFocus(GetDlgItem(chatWindow, 202));
}

std::wstring progressText(const transfer::Progress& item) {
    if (item.status.empty()) return L"Sin actividad";
    std::wstring text = item.status;
    if (item.id && item.total) {
        const uint64_t elapsed = std::max<ULONGLONG>(GetTickCount64() - item.started, 1);
        const uint64_t rate = item.bytes * 1000ull / elapsed;
        text += L" · " + std::to_wstring(item.bytes * 100ull / item.total) + L"%";
        if (rate) text += L" · " + std::to_wstring(rate / 1024) + L" KiB/s · " +
                          std::to_wstring((item.total - item.bytes + rate - 1) / rate) + L" s restantes";
    }
    return text + L"\r\n" + item.name;
}

INT_PTR CALLBACK progressProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM) {
    if (msg == WM_TIMER && wp == 1) {
        for (int i = 0; i < 2; ++i) if (transfers[i].id)
            SetDlgItemTextW(hwnd, i ? 211 : 213, progressText(transfers[i]).c_str());
        return TRUE;
    }
    if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL)) {
        if (!transfers[0].id && !transfers[1].id) ShowWindow(hwnd, SW_HIDE);
        return TRUE;
    }
    if (msg != WM_COMMAND) return FALSE;
    const int button = LOWORD(wp);
    if (button == 212 || button == 214) {
        const bool sending = button == 212;
        cancel_file(sending, transfers[sending].id, toolsGeneration);
        return TRUE;
    }
    if (button == 215 && transfers[0].complete) {
        const auto folder = transfer::downloads();
        if (!folder.empty()) ShellExecuteW(hwnd, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
        return TRUE;
    }
    return FALSE;
}

void updateProgress() {
    if (!file_progress(transfers[1], transfers[0], toolsGeneration)) return;
    if (!progressWindow) progressWindow = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(210),
                                                             g_visor, progressProc, 0);
    if (!progressWindow) return;
    for (int i = 0; i < 2; ++i) {
        const int label = i ? 211 : 213;
        SetDlgItemTextW(progressWindow, label, progressText(transfers[i]).c_str());
        EnableWindow(GetDlgItem(progressWindow, label + 1), transfers[i].id != 0);
    }
    if (transfers[0].id || transfers[1].id) SetTimer(progressWindow, 1, 500, nullptr);
    else KillTimer(progressWindow, 1);
    EnableWindow(GetDlgItem(progressWindow, 215), transfers[0].complete);
    EnableWindow(GetDlgItem(progressWindow, IDCANCEL), !transfers[0].id && !transfers[1].id);
    if (!IsWindowVisible(progressWindow)) ShowWindow(progressWindow, SW_SHOWNOACTIVATE);
}

INT_PTR CALLBACK noteProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) {
        SetWindowLongPtrW(hwnd, DWLP_USER, lp);
        SendDlgItemMessageW(hwnd, 222, EM_SETLIMITTEXT, 2000, 0);
        return TRUE;
    }
    if (msg == WM_CLOSE || (msg == WM_COMMAND && LOWORD(wp) == IDCANCEL)) {
        EndDialog(hwnd, IDCANCEL);
        return TRUE;
    }
    if (msg == WM_COMMAND && LOWORD(wp) == IDOK) {
        wchar_t text[2001]{};
        GetDlgItemTextW(hwnd, 222, text, 2001);
        if (std::wstring(text).find_first_not_of(L" \r\n\t") == std::wstring::npos) {
            SetFocus(GetDlgItem(hwnd, 222));
            return TRUE;
        }
        if (save_note(reinterpret_cast<const uint8_t*>(GetWindowLongPtrW(hwnd, DWLP_USER)), utf8(text))) {
            EnableWindow(GetDlgItem(hwnd, IDOK), FALSE);
            EnableWindow(GetDlgItem(hwnd, 222), FALSE);
            SetDlgItemTextW(hwnd, IDCANCEL, L"Cerrar");
            SetDlgItemTextW(hwnd, 221, L"Guardando en el panel…");
            SetTimer(hwnd, 1, 200, nullptr);
            return TRUE;
        }
    } else if (msg == WM_TIMER && wp == 1) {
        const auto result = note_result();
        if (result == NoteResult::Pending) return TRUE;
        KillTimer(hwnd, 1);
        if (result == NoteResult::Saved) { EndDialog(hwnd, IDOK); return TRUE; }
    } else return FALSE;
    SetDlgItemTextW(hwnd, 221, L"No se pudo guardar la nota. Podés volver a intentarlo.");
    EnableWindow(GetDlgItem(hwnd, IDOK), TRUE);
    EnableWindow(GetDlgItem(hwnd, 222), TRUE);
    return TRUE;
}

void resetTools(const EstadoSesion& state) {
    if (active_session(state) && toolsGeneration == state.generation) return;
    if (chatWindow) DestroyWindow(chatWindow);
    if (progressWindow) DestroyWindow(progressWindow);
    chatWindow = progressWindow = nullptr;
    chatDocked = false;
    transfers[0] = transfers[1] = {};
    toolsGeneration = state.generation;
}

void promptNotes() {
    SessionId id{};
    if (noteOpen) return;
    while (leer_sesion().rol == Rol::Ninguno && take_finished(id)) {
        noteOpen = true;
        DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(220), g_principal,
                        noteProc, reinterpret_cast<LPARAM>(id.data()));
        noteOpen = false;
    }
}
