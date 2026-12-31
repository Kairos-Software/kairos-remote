// Herramientas de la sesión. Solo se accede a las ventanas desde el hilo de interfaz.
ChatWindow chat;
HWND progressWindow = nullptr;
transfer::Progress transfers[2];
RectF chatButton, filesButton;
static constexpr uint32_t kChat = 3, kFiles = 4;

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
    const auto title = L"Enviar archivos · " + peerLabel;
    dialog.lpstrTitle = title.c_str();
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
    const auto state = snapshot();
    if (manager_allowed(state) && state.rol == Rol::Viendo) {
        openManager(state);
        if (managerWindow->hwnd) managerWindow->acceptDrop(std::move(paths), true);
    } else offerFiles(owner, viewerGeneration, std::move(paths));
}

void showChat(bool incoming) {
    const auto state = snapshot();
    if (!chat_allowed(state) || viewerGeneration != state.generation) return;
    chat.generation = viewerGeneration;
    chat.peer = state.otro;
    if (!chat.window) chat.dock = state.rol == Rol::Viendo ? g_visor : nullptr;  // 056: anclado a la pestaña
    // 055: en el equipo asistido, el nombre que eligió el técnico para el chat y la marca del relay.
    chat.assisted = state.rol == Rol::Compartiendo;
    chat.verified = chat.assisted && state.verified;
    if (chat.assisted && !state.chatName.empty()) chat.name = state.chatName;
    else chat.name = state.quien.empty() ? peerLabel : state.quien;
    if (!incoming) chat.show(false);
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

static INT_PTR CALLBACK progressProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_INITDIALOG) SetWindowLongPtrW(hwnd, DWLP_USER, lp);
    auto* ui = reinterpret_cast<SessionUI*>(GetWindowLongPtrW(hwnd, DWLP_USER));
    if (!ui) return FALSE;
    if (msg == WM_INITDIALOG) SetWindowTextW(hwnd, (L"Transferencia · " + ui->peerLabel).c_str());
    return ui->progressMessage(hwnd, msg, wp);
}

INT_PTR progressMessage(HWND hwnd, UINT msg, WPARAM wp) {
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
        cancel_file(sending, transfers[sending].id, viewerGeneration);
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
    if (!file_progress(transfers[1], transfers[0], viewerGeneration)) return;
    if (!progressWindow) progressWindow = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(210),
                                                             g_visor, progressProc, reinterpret_cast<LPARAM>(this));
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
