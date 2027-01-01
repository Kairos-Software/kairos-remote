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

static constexpr UINT_PTR kClipTimer = 57;
static constexpr uint32_t kCancelClip = 11;
RectF cancelClip;
ClipStatus shownClip;
bool swallowingPaste = false;

void startPaste(HWND hwnd, clipfiles::Paths paths, const kr_msg_input* click = nullptr) {
    if (!paste_files(viewerGeneration, std::move(paths), click)) {
        if (!snapshot().clipFiles.busy)
            MessageBoxW(hwnd, L"No se pudo leer la selección o falta el permiso de control.",
                        L"Copiar archivos", MB_ICONINFORMATION);
    }
}

void droppedFiles(HWND owner, HDROP drop) {
    POINT point{};
    const bool inside = DragQueryPoint(drop, &point) != FALSE;
    auto paths = clipfiles::readDrop(drop);
    DragFinish(drop);
    const auto state = snapshot();
    kr_msg_input click{};
    // 058: soltar fuera de la pantalla remota (por ejemplo sobre la barra) no descarta los archivos: sigue como antes.
    if (clipfiles_allowed(state) && state.rol == Rol::Viendo && (state.permisos & KR_PERM_CONTROL) && inside &&
        point.y >= static_cast<LONG>(barraPx) && normalize_point(imageRect, point, false, click)) {
        click.button = 1;
        startPaste(owner, std::move(paths), &click);
    } else if (manager_allowed(state) && state.rol == Rol::Viendo) {
        openManager(state);
        if (managerWindow->hwnd) managerWindow->acceptDrop(std::move(paths), true);
    } else offerFiles(owner, viewerGeneration, std::move(paths));
}

void refreshClip(HWND hwnd) {
    auto status = snapshot().clipFiles;
    if (!status.busy && GetTickCount64() >= status.until) status = {};
    if (status.managerWaiting && managerWindow && managerWindow->running)
        managerWindow->dispatched = GetTickCount64();  // el plazo de la orden comienza al darle el turno
    if (shownClip.text == status.text && shownClip.percent == status.percent &&
        shownClip.managerWaiting == status.managerWaiting && shownClip.busy == status.busy) return;
    shownClip = status;
    if (!status.text.empty()) mostrarBarra = true;
    if (pantallaCompleta) SetTimer(hwnd, kTimerBarra, 2500, nullptr);
    InvalidateRect(hwnd, nullptr, FALSE);
}

void drawClip(Graphics& gr, const ClipStatus& status, REAL width, REAL top, REAL u) {
    const REAL height = 38 * u;
    SolidBrush clipBackground(rgb(0x0b2038));
    gr.FillRectangle(&clipBackground, 0.f, top, width, height);
    const bool ready = status.text.find(L"Listo para pegar") == 0 || status.text == L"Pegado solicitado";
    const auto color = status.busy ? accent() : ready ? kVerde : kAmbar;
    const REAL margin = 16 * u;
    REAL right = width - margin;
    if (status.busy) {
        cancelClip = RectF(right - 30*u, top + 3*u, 30*u, 30*u);
        botonMarca(gr, cancelClip, L"", IcoCruz, false, hoverVisor == kCancelClip, 13*u);
        right = cancelClip.X - 8*u;
        texto(gr, std::to_wstring(status.percent) + L" %", L"Segoe UI", FontStyleBold, 13*u, color,
              RectF(right - 54*u, top, 54*u, height), StringAlignmentFar);
        right -= 62*u;
        LinearGradientBrush fill(RectF(0, top, width, height), rgb(0x00ffff), rgb(0x1f7bff), LinearGradientModeHorizontal);
        gr.FillRectangle(&fill, 0.f, top + height - 2*u, width * status.percent / 100.f, 2*u);
    }
    auto label = status.text;
    if (status.managerWaiting) label += L" · Gestor en espera";
    texto(gr, label, L"Segoe UI", FontStyleBold, 13*u, color, RectF(margin, top, right - margin, height),
          StringAlignmentNear);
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
