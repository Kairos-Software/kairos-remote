// Ventanas ocultas, sin identidad, instalación, portapapeles ni conexiones.
#include "principal.cpp"
#include <cstdlib>

#define CHECK(c) do { if (!(c)) { std::printf("FALLA %d: %s\n", __LINE__, #c); std::exit(1); } } while (0)

namespace {
bool previews = false;
template<class Paint>
void render(int w, int h, const std::wstring& name, Paint paint) {
    HDC screen = GetDC(nullptr);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, w, h);
    CHECK(dc && bitmap);
    auto previous = SelectObject(dc, bitmap);
    paint(dc);
    SelectObject(dc, previous);
    if (previews) {
        const CLSID png = {0x557cf406, 0x1a04, 0x11d3, {0x9a,0x73,0x00,0x00,0xf8,0x1e,0xf3,0x2e}};
        Bitmap image(bitmap, nullptr);
        CHECK(image.Save((name + L".png").c_str(), &png) == Ok);
    }
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(nullptr, screen);
}

// Entrada 055: el asistido no puede abrir el gestor.
void testManager() {
    auto view = std::make_shared<FileWindow>();
    EstadoSesion assisted;
    assisted.rol = Rol::Compartiendo;
    assisted.features = KR_FEATURES_KNOWN;
    assisted.permisos = 15;
    view->open(assisted, L"Asistido");
    CHECK(!view->hwnd);
    SessionUI ui;
    ui.updateProgress();
    CHECK(!ui.progressWindow);
    auto& local = view->panes[0];
    auto& remote = view->panes[1];
    local.device = L"SOPORTE";
    remote.device = L"RECEPCIÓN";
    local.code = L"111 222 333";
    remote.code = L"444 555 666";
    local.path = L"C:\\Documentos";
    remote.path = L"D:\\Proyectos";
    uint64_t stamp = 134422500000000000ull;
    const uint64_t sizes[] = {115343360, 865221, 5467856, 7625432, 74300};
    for (auto name : {L"Administración", L"Clientes", L"Facturación", L"Manuales", L"Presupuestos"})
        local.rows.push_back({transfer::Folder, name, {}, 0, stamp -= 890000000000ull});
    for (auto name : {L"Informe anual.pdf", L"Inventario.xlsx", L"Presentación.pptx", L"Resumen.zip", L"Servicios.docx"})
        local.rows.push_back({transfer::File, name, {}, sizes[local.rows.size() - 5], stamp -= 432000000000ull});
    for (auto name : {L"Archivo", L"Comercial", L"Diseño", L"Proveedores"})
        remote.rows.push_back({transfer::Folder, name, {}, 0, stamp -= 110110000000ull});
    remote.rows.push_back({transfer::File, L"Catálogo.pdf", {}, 3712234, stamp});
    remote.rows.push_back({transfer::File, L"Listado.xlsx", {}, 87654, stamp});
    local.reset();
    remote.reset();
    local.selected[5] = local.selected[6] = true;
    view->copy(0);
    CHECK(view->queue.size() == 2 && view->queue[0].name == remote.path);
    CHECK(view->queue.front().batch == view->queue.back().batch && view->queue.front().id != view->queue.back().id);
    FileWindow other;
    CHECK(other.queue.empty() && !other.running);
    view->progress = {L"Informe anual.pdf", L"Enviando", 115343360, 52428800, 1, GetTickCount64() - 5000};
    for (int i = 0; i < 3; ++i) {
        const int w = i == 1 ? 800 : 1366, h = i == 1 ? 600 : 715;
        render(w, h, i == 0 ? L"055-archivos-1366" : i == 1 ? L"055-archivos-800" : L"055-archivos-150",
               [&](HDC dc) { view->paint(dc, static_cast<REAL>(w), static_cast<REAL>(h), i == 2 ? 1.5f : 1.f); });
        CHECK(local.card.GetRight() < remote.card.X && local.card.Width == remote.card.Width);
        CHECK(remote.card.GetRight() < view->width && remote.card.GetBottom() < view->height - 87);
        CHECK(local.visible > 2 && local.address.Width > 100 && remote.columns[1] - remote.columns[0] > 90);
        for (const auto& hit : view->hits)
            CHECK(hit.box.X >= 0 && hit.box.GetRight() <= view->width && hit.box.GetBottom() <= view->height);
    }
    view->prompt = FileWindow::Replace;
    view->question = L"Informe anual.pdf";
    render(800, 600, L"055-archivos-conflicto", [&](HDC dc) { view->paint(dc, 800, 600, 1); });
    CHECK(view->hits.size() == 4);
    view->prompt = 0;
    local.select(1, false, false);
    local.select(3, true, false);
    CHECK(local.marked() == 2);
    local.select(5, false, true);
    CHECK(local.marked() == 3 && local.selected[4]);
    local.column = 2;
    local.descending = true;
    local.sortRows();
    CHECK(local.rows.front().size && !local.marked());
    view->cancel();
    CHECK(view->queue.empty());
    view->acceptDrop({L"C:\\archivo.txt"}, true);
    CHECK(!view->dropped.empty() && view->queue.empty());
    view->copy(0);
    CHECK(view->dropped.empty() && view->queue.size() == 1);
    view->cancel();
    CHECK(!view->enqueue(KR_FILE_BEGIN, true, {}, remote.path));
    CHECK(!view->enqueue(KR_FILE_BEGIN, true, std::vector<std::wstring>(4097), remote.path));
    remote.path.clear();
    remote.rows = {{transfer::Fixed, L"C:\\  Sistema", L"C:\\"}, {transfer::Fixed, L"D:\\  Datos", L"D:\\"},
                   {transfer::Removable, L"E:\\  USB", L"E:\\"}, {transfer::Shortcut, L"Escritorio", L"C:\\Escritorio"},
                   {transfer::Shortcut, L"Documentos", L"C:\\Documentos"}, {transfer::Shortcut, L"Descargas", L"C:\\Descargas"}};
    remote.reset();
    view->status.clear();
    local.selected[0] = true;
    render(1366, 715, L"055-archivos-unidades", [&](HDC dc) { view->paint(dc, 1366, 715, 1); });
    view->copy(0);
    CHECK(view->queue.empty());
}

// Entrada 054: historial de la versión que se compila.
void testChangelog() {
    const std::string running = kr_version();
    CHECK(std::wstring(kChangelog[0].version) == std::wstring(running.begin(), running.end()));
    for (size_t i = 1; i < sizeof kChangelog / sizeof kChangelog[0]; ++i) {
        CHECK(installation::compare_versions(kChangelog[i - 1].version, kChangelog[i].version) > 0);
        CHECK(std::wcslen(kChangelog[i].published) == 16 && kChangelog[i].summary[0]);
    }
    // La rueda solo desplaza dentro de la tarjeta y nunca más allá del final.
    history.first = 0;
    const PointF inside(history.card.X + 5, history.card.Y + 5);
    if (history.limit()) {
        CHECK(scrollHistory(inside.X, inside.Y, -120) && history.first > 0);
        for (int i = 0; i < 200; ++i) scrollHistory(inside.X, inside.Y, -120);
        CHECK(history.first == history.limit());
        CHECK(scrollHistory(inside.X, inside.Y, 120));
    }
    CHECK(!scrollHistory(history.card.X - 5, history.card.Y - 5, -120));
    history.first = 0;
}

void dialog_test(DialogMode mode, bool remote = false, SettingsPrompt prompt = SettingsPrompt::None, REAL dpi = 0) {
    DialogState state{mode, 0};
    state.prompt = prompt;
    if (remote) {
        state.enabled = state.remote = true;
        state.code = 960833734;
    }
    HWND window = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(100), g_principal,
                                      dialogProc, reinterpret_cast<LPARAM>(&state));
    CHECK(window);
    if (remote) {
        CHECK(GetWindowLongW(GetDlgItem(window, 102), GWL_STYLE) & ES_READONLY);
        SendMessageW(window, WM_COMMAND, 104, 0);
        CHECK(state.error && !state.pending);  // no hay trabajador en esta prueba
        state.pending = true;
        DeviceResult result;
        result.action = DeviceAction::Reveal;
        result.code = state.code;
        result.reply.http_status = 403;
        strcpy_s(result.reply.error, "sin_permiso");
        finishPasswordRequest(result, deviceError(result.reply));
        CHECK(!state.pending && state.error && std::wcsstr(state.error, L"permiso"));
        CHECK(!GetWindowTextLengthW(GetDlgItem(window, 102)));
        state.pending = true;
        strcpy_s(result.reply.password, "prueba");
        finishPasswordRequest(result, nullptr);
        CHECK(GetWindowTextLengthW(GetDlgItem(window, 102)) == 6);
        SendMessageW(window, WM_COMMAND, 104, 0);
        CHECK(!GetWindowTextLengthW(GetDlgItem(window, 102)));
        CHECK(SendDlgItemMessageW(window, 102, EM_GETPASSWORDCHAR, 0, 0) == L'•');
        SetDlgItemTextW(window, 103, L"contraseña de prueba");
        CHECK(!submitDialog(window, state) && state.error);
        clearRemoteField(window, 103);
        state.error = nullptr;
    } else if (prompt != SettingsPrompt::None) {
        if (dpi) {
            const HFONT old = state.font;
            layoutDialog(window, state, dpi);
            if (old) DeleteObject(old);
        }
        CHECK(!(GetWindowLongW(GetDlgItem(window, 103), GWL_STYLE) & WS_VISIBLE));
        if (prompt == SettingsPrompt::Name) {
            CHECK(GetWindowLongW(GetDlgItem(window, 102), GWL_STYLE) & WS_VISIBLE);
            CHECK(!SendDlgItemMessageW(window, 102, EM_GETPASSWORDCHAR, 0, 0));
            CHECK(!(GetWindowLongW(GetDlgItem(window, 101), GWL_STYLE) & WS_VISIBLE));
            const auto before = draftName;
            SetDlgItemTextW(window, 102, L"PC\t2");
            CHECK(!submitDialog(window, state) && state.error && draftName == before);
            state.error = nullptr;
            SetDlgItemTextW(window, 102, (std::wstring(63, L'x') + L"\U0001f4bbz").c_str());
            CHECK(submitDialog(window, state) && draftName == std::wstring(63, L'x') + L"\U0001f4bb");
            SetDlgItemTextW(window, 102, L"");
            CHECK(submitDialog(window, state) && draftName.empty());
            SetDlgItemTextW(window, 102, L"Recepción · Sucursal Norte");
            CHECK(submitDialog(window, state) && draftName == L"Recepción · Sucursal Norte");
        } else {
            CHECK(GetWindowLongW(GetDlgItem(window, 101), GWL_STYLE) & WS_VISIBLE);
            CHECK(!(GetWindowLongW(GetDlgItem(window, 102), GWL_STYLE) & WS_VISIBLE));
        }
    } else if (mode == DialogMode::Access) {
        CHECK(!IsWindowEnabled(GetDlgItem(window, 102)));
        SendMessageW(window, WM_COMMAND, 101, 0);
        CHECK(state.enabled && IsWindowEnabled(GetDlgItem(window, 102)));
        CHECK(!submitDialog(window, state) && state.error);
        state.error = nullptr;
    }
    if (mode != DialogMode::Install && prompt == SettingsPrompt::None) {
        CHECK(state.fields[0].GetBottom() < state.fields[1].Y);
        CHECK(SendDlgItemMessageW(window, 103, EM_GETPASSWORDCHAR, 0, 0) == L'•');
        SendMessageW(window, WM_COMMAND, 105, 0);
        CHECK(!SendDlgItemMessageW(window, 103, EM_GETPASSWORDCHAR, 0, 0));
        SendMessageW(window, WM_COMMAND, 105, 0);
        if (mode == DialogMode::Account) CHECK(!submitDialog(window, state) && state.error);
    }
    RECT r{};
    GetClientRect(window, &r);
    std::wstring file = remote ? L"dialog-equipo" : L"dialog-" + std::to_wstring(static_cast<int>(mode));
    if (prompt == SettingsPrompt::Name) file = L"dialog-nombre";
    if (prompt == SettingsPrompt::Leave) file = L"dialog-aplicar";
    if (dpi) file += L"-dpi150";
    render(r.right, r.bottom, file, [&](HDC dc) {
        paintDialog(dc, static_cast<REAL>(r.right), static_cast<REAL>(r.bottom), state);
        for (int id : {101, 102, 104, 105, IDOK, IDCANCEL}) {
            if (id == 102 && prompt != SettingsPrompt::Name) continue;
            HWND child = GetDlgItem(window, id);
            if (!(GetWindowLongW(child, GWL_STYLE) & WS_VISIBLE)) continue;
            RECT bounds{};
            GetWindowRect(child, &bounds);
            MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&bounds), 2);
            CHECK(bounds.left >= 0 && bounds.right <= r.right && bounds.bottom <= r.bottom);
            const int saved = SaveDC(dc);
            SetViewportOrgEx(dc, bounds.left, bounds.top, nullptr);
            IntersectClipRect(dc, 0, 0, bounds.right - bounds.left, bounds.bottom - bounds.top);
            if (id == 102) {
                // El EDIT de un diálogo oculto omite el texto al recibir WM_PRINTCLIENT.
                // Usar su contenido, fuente, colores y rectángulo de edición reales.
                wchar_t text[131]{};
                CHECK(GetWindowTextW(child, text, 131) && draftName == text);
                RECT area{};
                SendMessageW(child, EM_GETRECT, 0, reinterpret_cast<LPARAM>(&area));
                CHECK(area.right > area.left && area.bottom > area.top);
                SelectObject(dc, state.font);
                editColor(reinterpret_cast<WPARAM>(dc));
                DrawTextW(dc, text, -1, &area, DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX);
            } else SendMessageW(child, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
            RestoreDC(dc, saved);
        }
    });
    DestroyWindow(window);
    if (state.font) DeleteObject(state.font);
}

int promptChoice = 0;
void CALLBACK answerPrompt(HWND owner, UINT, UINT_PTR timer, DWORD) {
    KillTimer(owner, timer);
    HWND prompt = GetLastActivePopup(owner);
    CHECK(prompt != owner && GetWindow(prompt, GW_OWNER) == owner);
    SendMessageW(prompt, WM_COMMAND, promptChoice, 0);
}

void testPreferences() {
    wchar_t base[MAX_PATH]{};
    CHECK(GetTempPathW(MAX_PATH, base));
    g_config.carpeta = std::wstring(base) + L"kr-ajustes-" + std::to_wstring(GetCurrentProcessId()) +
                       L"-" + std::to_wstring(GetTickCount());
    CHECK(CreateDirectoryW(g_config.carpeta.c_str(), nullptr));
    loadPreferences();
    settingsOpen = true;
    selected = General;
    CHECK(!pendingPreferences() && savedName.empty());
    // Entrada 050: por omisión, cerrar la ventana deja la app en la bandeja; el ícono muestra el ID.
    CHECK(groups[Security].fields[closeToTrayField].value == 1);
    CHECK(textoBandeja(12345678) == L"Kairos Remote · ID 012 345 678" && textoBandeja(0) == L"Kairos Remote");
    changePreference(0);
    CHECK(pendingPreferences() && !groups[General].fields[0].value);
    changePreference(0);
    CHECK(!pendingPreferences());
    changePreference(startupField);
    CHECK(!applyPreferences() && pendingPreferences() && !settingsMessage.empty());
    discardPreferences();
    selected = Appearance;
    changePreference(0);
    CHECK(accent() == kAcento && pendingPreferences());
    selected = Security;
    changePreference(0);
    changePreference(2);
    selected = Privacy;
    CHECK(sessionOptions().privacyMode);
    {
        EstadoSesion request;
        request.features = KR_FEATURE_SYSTEM | KR_FEATURE_PRIVACY;
        request.permisos = KR_PERM_VIEW;
        CHECK(!desktopConsent(request));
        request.permisos |= KR_PERM_CONTROL;
        CHECK(desktopConsent(request) && std::wcsstr(desktopConsent(request), L"ocultar"));
        request.features = KR_FEATURE_FLOW | KR_FEATURE_FILES | KR_FEATURE_CHAT;
        CHECK(!desktopConsent(request));
    }
    changePreference(privacyModeField);
    CHECK(!sessionOptions(&Option::draft).privacyMode);
    changePreference(0);
    selected = Display;
    changePreference(0);
    changePreference(1);
    CHECK(sessionOptions().accept && sessionOptions().fps == 30 && sessionOptions().kbps == 8000);
    {  // entrada 047: «Automático» queda en 60 FPS con el ritmo variable
        const int previo = groups[Display].fields[1].value;
        groups[Display].fields[1].value = 4;
        CHECK(sessionOptions().autoFps && sessionOptions().fps == 60);
        groups[Display].fields[1].value = 3;
        CHECK(!sessionOptions().autoFps && sessionOptions().fps == 60);
        groups[Display].fields[1].value = previo;
    }
    CHECK(GetFileAttributesW(preferences.c_str()) == INVALID_FILE_ATTRIBUTES);
    selected = General;
    focused = nameField;
    for (REAL dpi : {0.f, 1.5f}) {
        dialog_test(DialogMode::Access, false, SettingsPrompt::Name, dpi);
        dialog_test(DialogMode::Access, false, SettingsPrompt::Leave, dpi);
    }
    CHECK(nombre_visible() == utf8(systemName) && savedName.empty());
    for (const SIZE size : {SIZE{800,600}, SIZE{1366,715}, SIZE{3840,2160}, SIZE{360,380}}) {
        const int w = size.cx, h = size.cy;
        render(w, h, L"ajustes-aplicar-" + std::to_wstring(w), [&](HDC dc) { dibujar(dc, w, h); });
        CHECK(fieldBox[nameField].GetBottom() <= discardBox.Y && discardBox.X >= fieldBox[0].X);
        CHECK(discardBox.GetRight() < applyBox.X && applyBox.GetRight() <= w && applyBox.GetBottom() <= h);
    }
    render(800, 600, L"ajustes-aplicar-800-dpi150", [&](HDC dc) {
        Graphics g(dc);
        g.Clear(rgb(kFondo));
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        paintPreferences(g, 800, 600, 52, .67f, 1.5f);
    });
    CHECK(fieldBox[nameField].GetBottom() <= applyBox.Y && applyBox.GetBottom() <= 600);
    auto key = [](WPARAM code) { SendMessageW(g_principal, WM_KEYDOWN, code, 0); };
    auto click = [](const RectF& box) {
        SendMessageW(g_principal, WM_LBUTTONUP, 0, MAKELPARAM(static_cast<int>(box.X + 4), static_cast<int>(box.Y + 4) + stripHeight(1366)));
    };
    key(VK_TAB);
    CHECK(focused == applyFocus);
    key(VK_RETURN);  // Sin servicio de sesiones: debe revertir el archivo nuevo.
    CHECK(pendingPreferences() && settingsMessage == L"No se pudieron aplicar las opciones de sesión.");
    CHECK(GetFileAttributesW(preferences.c_str()) == INVALID_FILE_ATTRIBUTES);
    CHECK(WritePrivateProfileStringW(L"Kairos", L"skipInstall", L"1", preferences.c_str()));
    CHECK(WritePrivateProfileStringW(L"Otra", L"conservar", L"7", preferences.c_str()));
    HANDLE locked = CreateFileW(preferences.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(locked != INVALID_HANDLE_VALUE);
    CHECK(!applyPreferences() && pendingPreferences() && settingsMessage == L"No se pudieron guardar los ajustes.");
    CloseHandle(locked);
    click(applyBox);
    CHECK(pendingPreferences() && sessionOptions().accept && accent() == kAcento);
    CHECK(GetPrivateProfileIntW(L"Kairos", L"accent", 99, preferences.c_str()) == 99);
    CHECK(GetPrivateProfileIntW(L"Kairos", L"skipInstall", 0, preferences.c_str()) == 1);
    draftName = L"Recepción 東京 \U0001f4bb";
    CHECK(applyPreferences([](SessionOptions options) {
        return !options.accept && options.fps == 20 && options.kbps == 14000;  // Alta: 14 Mbps (entrada 045)
    }));
    CHECK(!pendingPreferences() && settingsMessage == L"Cambios guardados" && accent() != kAcento);
    CHECK(nombre_visible() == utf8(draftName));
    loadPreferences();
    CHECK(savedName == L"Recepción 東京 \U0001f4bb" && savedName == draftName);
    CHECK(!sessionOptions().privacyMode);
    CHECK(!sessionOptions().accept && groups[Privacy].fields[0].value && groups[Security].fields[2].value);
    CHECK(GetPrivateProfileIntW(L"Otra", L"conservar", 0, preferences.c_str()) == 7);
    CHECK(GetPrivateProfileIntW(L"Kairos", L"skipInstall", 0, preferences.c_str()) == 1);
    changePreference(0);
    key(VK_UP);
    CHECK(focused == discardFocus);
    key(VK_RETURN);
    CHECK(!pendingPreferences());
    changePreference(0);
    click(discardBox);
    CHECK(!pendingPreferences());
    draftName.clear();
    auto answer = [](int choice) {
        promptChoice = choice;
        CHECK(SetTimer(g_principal, 1234, 20, answerPrompt));
    };
    answer(IDCANCEL);
    click(fieldBox[nameField]);
    CHECK(settingsOpen && draftName.empty() && focused == nameField);
    answer(IDCANCEL);
    key(VK_ESCAPE);
    CHECK(settingsOpen && pendingPreferences());
    answer(IDOK);
    key(VK_F2);
    CHECK(settingsOpen && pendingPreferences() && nombre_visible() == utf8(savedName));
    answer(101);
    click(backBox);
    CHECK(!settingsOpen && !pendingPreferences() && draftName == savedName);
    key(VK_F2);
    draftName.clear();
    CHECK(applyPreferences([](SessionOptions) { return true; }));
    loadPreferences();
    CHECK(savedName.empty() && nombre_visible() == utf8(systemName));
    kr_msg_settings batch{};
    batch.op = KR_SETTINGS_APPLY;
    addSetting(batch, 15, 4);
    addSetting(batch, 17, 0);
    strcpy_s(batch.name, "Caja norte");
    CHECK(applyRemote(batch, [](SessionOptions o){return o.autoFps;}) == L"Cambios guardados");
    loadPreferences();
    CHECK(savedName == L"Caja norte" && sessionOptions().autoFps);
    // 055: nombre en el chat (Privacidad), distinto del nombre del equipo; vacío vuelve al del equipo.
    draftChatName = L"Ana de Soporte";
    CHECK(pendingPreferences() && applyPreferences([](SessionOptions) { return true; }));
    loadPreferences();
    CHECK(savedChatName == L"Ana de Soporte" && chatDisplayName() == L"Ana de Soporte" && chat_name() == "Ana de Soporte");
    draftChatName.clear();
    CHECK(applyPreferences([](SessionOptions) { return true; }));
    CHECK(chatDisplayName() == L"Caja norte" && chat_name() == "Caja norte");
    batch.pairs[1] = 5;
    CHECK(applyRemote(batch) == L"Valor inválido." && !pendingPreferences());
    batch.pairs[0] = 2;  // la instalación solo se informa
    CHECK(applyRemote(batch) == L"Opción no permitida." && !pendingPreferences());
    CHECK(DeleteFileW(preferences.c_str()) && RemoveDirectoryW(g_config.carpeta.c_str()));
    g_config.carpeta.clear();
}

void testPaste() {
    std::wstring code;
    for (auto valid : {L"960833734", L" 960 833 734 ", L"960-833.734", L"960\t833 734\r\n"}) {
        CHECK(parsePastedCode(valid, wcslen(valid) + 1, code) && code == L"960833734");
    }
    for (auto bad : {L"", L"000000000", L"96083373", L"9608337345", L"96083373a", L"ID 960833734", L"１23456789"})
        CHECK(!parsePastedCode(bad, wcslen(bad) + 1, code) && code == L"960833734");
    CHECK(!parsePastedCode(L"123456789", 9, code) && !parsePastedCode(nullptr, 0, code));
}

void measurePage(const char* section, int w, int h, const Vista& view) {
    render(w, h, L"medir", [&](HDC dc) {
        LARGE_INTEGER freq, start, finish;
        QueryPerformanceFrequency(&freq);
        auto measure = [&](const char* operation, int count, auto draw) {
            GdiFlush();
            QueryPerformanceCounter(&start);
            for (int i = 0; i < count; ++i) draw(i);
            GdiFlush();
            QueryPerformanceCounter(&finish);
            std::printf("%s %dx%d %s: %.2f ms por dibujo\n", section, w, h, operation,
                        (finish.QuadPart - start.QuadPart) * 1000. / freq.QuadPart / count);
        };
        measure("primer dibujo", 1, [&](int) { dibujar(dc, w, h, &view); });
        measure("completo", 10, [&](int) { dibujar(dc, w, h, &view); });
        if (w == 1920) {
            const RectF button = page == 2 ? devices.rows.front().connect : requestBox;
            measure("hover menu/boton", 12, [&](int i) {
                const auto& box = i % 2 ? button : menu[1];
                const int saved = SaveDC(dc);
                HRGN region = CreateRectRgn(0, 0, 0, 0);
                changeHover(hitTest(box.X + 2, box.Y + 2), [&](const RECT& r) {
                    HRGN piece = CreateRectRgnIndirect(&r);
                    CombineRgn(region, region, piece, RGN_OR);
                    DeleteObject(piece);
                });
                CHECK(SelectClipRgn(dc, region) > NULLREGION);
                DeleteObject(region);
                dibujar(dc, w, h, &view);
                RestoreDC(dc, saved);
            });
            hover = 0;
        }
    });
}

void testHover() {
    hover = 0;
    std::vector<RECT> dirty;
    auto record = [&](const RECT& r) { dirty.push_back(r); };
    changeHover(2, record);
    CHECK(hover == 2 && dirty.size() == 1);
    changeHover(2, record);
    CHECK(dirty.size() == 1);
    changeHover(16, record);
    CHECK(dirty.size() == 3 && EqualRect(&dirty[0], &dirty[1]));
    CHECK(dirty[1].right < dirty[2].left && dirty[2].left <= devices.own.X &&
          dirty[2].right >= devices.own.GetRight());
    changeHover(0, record);
    CHECK(hover == 0 && dirty.size() == 4 && EqualRect(&dirty[2], &dirty[3]));
    CHECK(hoverBox(-1).Width == 0 && hoverBox(9999).Width == 0);
}

void testMembership(Vista view) {
    CHECK(!linkedToAccount(view.codigo));
    CHECK(typedCode(L"123 456 789", view.codigo) == 0);
    CHECK(typedCode(L"960833734", view.codigo) == 0);
    CHECK(typedCode(L"960 834 755", view.codigo) == 960834755);
    for (const auto* text : {L"", L"abc", L"012345678", L"12345678", L"9876543210", L"12345678a"})
        CHECK(!typedCode(text, view.codigo));
    DeviceResult refresh;
    refresh.reply.http_status = 200;
    refresh.devices = devices.list;
    refresh.devices[0].online_seconds++;
    devices.loading = true;
    CHECK(!acceptList(refresh) && !devices.loading);
    refresh.devices[0].online_seconds += 3600;
    CHECK(acceptList(refresh));
    view.codigo = devices.list[1].code;
    CHECK(!linkedToAccount(view.codigo));
    devices.list[1].linked = -1;
    CHECK(!linkedToAccount(view.codigo));
    devices.list[1].linked = 0;
    for (const bool linked : {false, true}) {
        devices.list[1].linked = linked ? 1 : 0;
        CHECK(linkedToAccount(view.codigo) == linked);
        const std::wstring suffix = linked ? L"-agregado" : L"-sin-agregar";
        settingsOpen = false;
        render(1366, 715, L"equipos-propio" + suffix, [&](HDC dc) { dibujar(dc, 1366, 715, &view); });
        CHECK(devices.own.Width > 0 && devices.own.GetBottom() < devices.search.Y);
        CHECK(hitTest(devices.own.X + 2, devices.own.Y + 2) == 16);
        // Entrada 050: «Cerrar sesión» también en Mis equipos, sin tapar el buscador.
        CHECK(devices.logout.Width > 0 && devices.logout.GetRight() <= devices.search.X);
        CHECK(hitTest(devices.logout.X + 2, devices.logout.Y + 2) == 17);
        testHover();
        settingsOpen = true;
        selected = Account;
        CHECK(showingDevices());
        for (const auto size : {SIZE{360,380}, SIZE{800,600}, SIZE{1366,715}}) {
            render(size.cx, size.cy, L"cuenta-" + std::to_wstring(size.cx) + suffix,
                   [&](HDC dc) { dibujar(dc, size.cx, size.cy, &view); });
            CHECK(fieldBox[1].Width > 0 && fieldBox[1].Y > fieldBox[0].GetBottom());
            CHECK(fieldBox[1].GetRight() <= size.cx && fieldBox[1].GetBottom() <= size.cy);
        }
        selected = General;
        CHECK(!showingDevices());
    }
    settingsOpen = false;
    CHECK(showingDevices());
    devices.list[1].linked = 0;
}

void testDevicePage() {

    CHECK(elapsedText(0) == L"menos de un minuto" && elapsedText(60) == L"1 minuto");
    CHECK(elapsedText(3599) == L"59 minutos" && elapsedText(3600) == L"1 hora");
    CHECK(elapsedText(10800) == L"3 horas" && elapsedText(86400) == L"1 día");
    CHECK(elapsedText(172800) == L"2 días" && elapsedText(2592000) == L"1 mes");
    CHECK(elapsedText(5184000) == L"2 meses" && elapsedText(31536000) == L"1 año");
    CHECK(elapsedText(63072000) == L"2 años");
    Vista view;
    view.account = L"soporte.demo";
    view.codigo = 123456789;
    view.estado = Estado::EnLinea;
    page = 2;
    settingsOpen = false;
    devices.active = devices.loaded = true;
    devices.account = view.account;
    const char* names[] = {"CAJA-01", "Depósito central", "Tablet de recepción", "Mostrador", "Oficina norte"};
    const char* clients[] = {"Estudio Sur", "Mercado del Centro", "Farmacia Avenida", "Óptica Norte", "Librería Río"};
    for (unsigned i = 0; i < 15; ++i) {
        kr_panel_device d{};
        d.code = 960833734 + i * 1021;
        strcpy_s(d.name, names[i % 5]);
        strcpy_s(d.client, clients[i % 5]);
        strcpy_s(d.system, i % 5 == 2 ? "android" : "windows");
        strcpy_s(d.system_version, i % 5 == 2 ? "13" : "10.0.19044");
        strcpy_s(d.kairos_version, "0.5.0");
        d.online = i % 3 != 1;
        d.online_seconds = i == 0 ? 10800 : 420;
        d.last_seen_seconds = 172800;
        d.battery = i % 3 == 0 ? 87 : i % 3 == 2 ? 41 : -1;
        d.charging = d.battery < 0 ? -1 : i % 3 == 0;
        d.linked = i % 2 == 0;  // entrada 044: «Vinculado» o el botón «Vincular»
        devices.list.push_back(d);
    }
    CHECK(matchesDevice(devices.list[1], L"depósito") && matchesDevice(devices.list[0], L"960 833"));
    CHECK(!matchesDevice(devices.list[0], L"lejos"));
    if (GetEnvironmentVariableW(L"KR_MEDIR_INICIO", nullptr, 0))
        measurePage("equipos", 1920, 1040, view);
    for (const SIZE size : {SIZE{1366,715}, SIZE{800,600}, SIZE{360,380}, SIZE{3840,2160}}) {
        const int w = size.cx, h = size.cy;
        render(w, h, L"equipos-" + std::to_wstring(w), [&](HDC dc) {
            dibujar(dc, w, h, &view);
        });
        CHECK(!devices.rows.empty() && devices.matches == 15);
        REAL bottom = devices.search.GetBottom();
        for (const auto& row : devices.rows) {
            CHECK(row.box.Y >= bottom && row.box.GetRight() <= w && row.box.GetBottom() <= h);
            CHECK(row.copy.X >= row.box.X && row.copy.GetRight() <= row.password.X &&
                  row.password.GetRight() <= row.connect.X && row.connect.GetRight() <= row.box.GetRight());
            CHECK(row.connect.GetBottom() <= row.box.GetBottom());
            CHECK(deviceHit(row.copy.X + 1, row.copy.Y + 1) == 20 + static_cast<int>(row.index) * kSlots);
            CHECK(deviceHit(row.box.X + 3, row.box.Y + 3) == 23 + static_cast<int>(row.index) * kSlots);
            if (row.link.Width > 0) CHECK(deviceHit(row.link.X + 2, row.link.Y + 2) == 24 + static_cast<int>(row.index) * kSlots &&
                                          row.link.GetRight() <= row.box.GetRight());
            bottom = row.box.GetBottom();
        }
        CHECK(devices.next.Y >= bottom && devices.next.GetBottom() <= h);
        const auto row = devices.rows.front().box;
        clickDevice(g_principal, row.X + 3, row.Y + 3, false);
        CHECK(devices.clickedCode == devices.list.front().code);
        devices.clickedCode = 123456789;
        clickDevice(g_principal, row.X + 3, row.Y + 3, true);
        CHECK(devices.notice.empty());
        devices.clickedCode = devices.list.front().code;
        clickDevice(g_principal, row.X + 3, row.Y + 3, true);
        CHECK(!devices.notice.empty());  // sin relay de prueba
        devices.notice.clear();
        scrollDevices(g_principal, 1);
        CHECK(devices.first == devices.perPage);
        scrollDevices(g_principal, -1);
    }
    testMembership(view);
    deviceDpi = 1.5f;
    render(800, 600, L"equipos-800-dpi150", [&](HDC dc) { dibujar(dc, 800, 600, &view); });
    CHECK(!devices.rows.empty() && devices.rows.back().box.GetBottom() <= devices.next.Y);
    deviceDpi = 0;
    devices.list.clear();
    devices.loaded = false;
    devices.loading = true;
    render(800, 600, L"equipos-cargando", [&](HDC dc) { dibujar(dc, 800, 600, &view); });
    CHECK(devices.rows.empty() && devices.login.Width == 0);
    CHECK(!devices.own.Width);
    devices.loading = false;
    devices.loaded = true;
    render(800, 600, L"equipos-vacio", [&](HDC dc) { dibujar(dc, 800, 600, &view); });
    CHECK(devices.rows.empty() && devices.login.Width == 0);
    CHECK(devices.own.Width > 0 && devices.search.Width > 0);
    for (const wchar_t c : std::wstring(L"987654321")) SendMessageW(g_principal, WM_CHAR, c, 0);
    for (const auto size : {SIZE{360,380}, SIZE{800,600}}) {
        render(size.cx, size.cy, L"equipos-agregar-id-" + std::to_wstring(size.cx),
               [&](HDC dc) { dibujar(dc, size.cx, size.cy, &view); });
        CHECK(devices.addCode == 987654321 && devices.search.GetRight() < devices.add.X);
        CHECK(hitTest(devices.add.X + 1, devices.add.Y + 1) == 15);
        CHECK(devices.logout.Width > 0 && !devices.logout.IntersectsWith(devices.search) &&
              !devices.logout.IntersectsWith(devices.add) && devices.logout.GetRight() <= size.cx);
    }
    devices.query.clear();
    DeviceResult failure;
    CHECK(acceptList(failure) && !devices.loaded && !devices.error.empty());
    render(800, 600, L"equipos-error", [&](HDC dc) { dibujar(dc, 800, 600, &view); });
    CHECK(devices.rows.empty() && devices.login.Width == 0);
    CHECK(!devices.own.Width);
    view.account.clear();
    render(800, 600, L"equipos-sin-cuenta", [&](HDC dc) { dibujar(dc, 800, 600, &view); });
    CHECK(devices.login.Width > 0 && devices.rows.empty() && !devices.logout.Width);
    leaveDevices(g_principal);
    page = 0;
    CHECK(!showingDevices());
}
void testTabs() {
    const uint32_t code = 111222333;
    CHECK(tabName(code, L"Taller", L"PC") == L"Taller");
    CHECK(tabName(code, L"", L"PC") == L"PC");
    CHECK(tabName(code, L"", L"") == L"111 222 333");
    CHECK(layoutTabs(0, 1, 0, 0).slots.empty() && !hasTechnicians());
    tabs = {{1, code, L"Caja central", {}, Rol::Viendo}, {2, 222333444, L"Recepción", {}, Rol::Pidiendo},
            {3, 333444555, L"Depósito", L"El otro equipo terminó la sesión.", Rol::Ninguno}};
    CHECK(hasTechnicians());
    auto layout = layoutTabs(800, 1, 0, 0);
    CHECK(layout.slots.size() == 3 && !layout.next.Width && layout.height == 54);
    CHECK(hitTab(layout, -1, 7).action == TabAction::None);
    CHECK(hitTab(layout, 15, 15).id == 0);
    for (const auto& slot : layout.slots) {
        CHECK(hitTab(layout, slot.box.X + 3, 15).id == slot.id);
        CHECK(hitTab(layout, slot.close.X + 3, 15).action == TabAction::Close);
    }
    auto dialog = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(230), g_principal, closeProc, 0);
    CHECK(dialog && GetDlgItem(dialog, 231) && GetDlgItem(dialog, 232) && GetDlgItem(dialog, IDCANCEL));
    CHECK(!IsWindowEnabled(GetDlgItem(dialog, 232)));
    DestroyWindow(dialog);
    CHECK(!tabShortcut(VK_TAB, true, false, true) && !tabShortcut('W', true, false, true));
    CHECK(!tabShortcut(VK_TAB, false, false, false));
    CHECK(tabShortcut(VK_TAB, true, false, false) && activeTab == 1);
    CHECK(tabShortcut(VK_TAB, true, true, false) && !activeTab);
    Vista demo;
    savedName = L"SOPORTE-DEMO";
    demo.codigo = 456123789;
    demo.estado = Estado::EnLinea;
    settingsOpen = false;
    page = 0;
    feedback.clear();
    target.clear();
    auto home = [&](HDC dc, int w, int h) {
        const int top = stripHeight(w);
        Surface content;
        CHECK(content.create(dc, w, h-top));
        dibujar(content.dc, w, h-top, &demo);
        BitBlt(dc, 0, top, w, h-top, content.dc, 0, 0, SRCCOPY);
        content.reset();
        drawStrip(dc, w, tabScale(w));
    };
    render(1280, 720, L"053-inicio", [&](HDC dc) { home(dc, 1280, 720); });
    selectTab(1);
    wchar_t title[128]{};
    GetWindowTextW(g_principal, title, 128);
    CHECK(std::wstring(title) == L"Caja central · Kairos Remote");
    auto ui = std::make_shared<SessionUI>();
    ui->viewerGeneration = 1;
    ui->peerLabel = tabs[0].name;
    EstadoSesion state;
    state.rol = Rol::Viendo;
    state.otro = code;
    state.generation = 1;
    state.features = KR_FEATURES_KNOWN;
    state.permisos = kSessionPermissions;
    state.screens.count = 2;
    state.screens.selected = 1;
    CHECK(ui->createViewer(state) && GetParent(ui->g_visor) == g_principal);
    views[1] = ui;
    arrangeTabs();
    RECT child{};
    GetClientRect(ui->g_visor, &child);
    CHECK(child.right == 1366 && child.bottom == 715 - stripHeight(1366));
    CHECK(GetWindowLongW(ui->g_visor, GWL_STYLE) & WS_VISIBLE);
    render(1280, 720, L"053-sesion", [&](HDC dc) {
        const int top = stripHeight(1280), h = 720 - top;
        Surface content;
        CHECK(content.create(dc, 1280, h));
        // Imagen de prueba generada localmente, sin capturar el escritorio real.
        savedName = L"CAJA-CENTRAL";
        demo.codigo = code;
        dibujar(content.dc, 1280, h - 52, &demo);
        BITMAPINFO info{};
        info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        info.bmiHeader.biWidth = 1280;
        info.bmiHeader.biHeight = -(h - 52);
        info.bmiHeader.biPlanes = 1;
        info.bmiHeader.biBitCount = 32;
        ui->visible.width = 1280;
        ui->visible.height = h - 52;
        ui->visible.pixels.resize(1280 * (h - 52) * 4);
        SelectObject(content.dc, content.previous);
        CHECK(GetDIBits(dc, content.bmp, 0, h - 52, ui->visible.pixels.data(), &info, DIB_RGB_COLORS));
        SelectObject(content.dc, content.bmp);
        ui->dibujarVisor(content.dc, 1280, static_cast<REAL>(h), &state);
        CHECK(ui->viewerHome.Width && ui->viewerHome.X > 0 && ui->settingsButton.Width > 0);
        CHECK(!ui->settingsButton.IntersectsWith(ui->chatButton));
        auto old = state;
        old.features &= ~KR_FEATURE_SETTINGS;
        CHECK(!settings_allowed(old));
        old = state;
        old.permisos = KR_PERM_VIEW;
        CHECK(!settings_allowed(old));
        BitBlt(dc, 0, top, 1280, h, content.dc, 0, 0, SRCCOPY);
        content.reset();
        drawStrip(dc, 1280, 1);
    });
    for (bool busy : {true, false}) {
        state.clipFiles = {busy ? L"Copiando 3 elementos al equipo remoto" : L"Listo para pegar", busy, false, 45};
        render(1280, 720, busy ? L"057-copiando" : L"057-listo", [&](HDC dc) {
            const int top = stripHeight(1280);
            Surface content;
            CHECK(content.create(dc, 1280, 720 - top));
            ui->dibujarVisor(content.dc, 1280, static_cast<REAL>(720 - top), &state);
            CHECK((ui->cancelClip.Width > 0) == busy);
            BitBlt(dc, 0, top, 1280, 720 - top, content.dc, 0, 0, SRCCOPY);
            content.reset();
            drawStrip(dc, 1280, 1);
        });
    }
    selectTab(3);
    CHECK(!(GetWindowLongW(ui->g_visor, GWL_STYLE) & WS_VISIBLE));
    ui->closeWindows();
    views.clear();
    render(800, 600, L"053-terminada", [&](HDC dc) {
        drawWaiting(dc, 800, 600, tabs[2], 1);
        drawStrip(dc, 800, 1);
        CHECK(reconnectBox.Width && closeTabBox.Width && !reconnectBox.IntersectsWith(closeTabBox));
    });
    CHECK(tabShortcut('W', true, false, false) && activeTab == 2);
    tabs[0].role = Rol::Ninguno;
    closeTab(2);
    CHECK(activeTab == 1 && !hasTechnicians());
    closeTab(1);
    CHECK(!activeTab && tabs.empty());
    for (uint32_t i = 1; i <= 16; ++i)
        tabs.push_back({i, code + i, L"Oficina " + std::to_wstring(i), {}, Rol::Viendo});
    for (REAL dpi : {1.f, 1.5f}) {
        layout = layoutTabs(800, dpi, 0, 16);
        CHECK(layout.first > 0 && layout.slots.back().id == 16);
        CHECK(layout.height == 54 * dpi && layout.next.GetRight() <= 800);
        for (const auto& slot : layout.slots)
            CHECK(slot.box.Width >= 148 * dpi && slot.box.GetRight() <= layout.next.X);
        CHECK(hitTab(layout, layout.previous.X + 2, 20).action == TabAction::Previous);
        CHECK(hitTab(layout, layout.next.X + 2, 20).action == TabAction::Next);
    }
    savedName = L"SOPORTE-DEMO";
    firstTab = 4;
    render(800, 600, L"053-muchas", [&](HDC dc) { home(dc, 800, 600); });
    tabs.clear();
    firstTab = 0;
    savedName.clear();
    Notice bar;
    bar.modoAviso = 2;
    state.rol = Rol::Compartiendo;
    state.quien = L"111 222 333 · SOPORTE";
    bar.people.push_back(state);
    render(790, 66, L"aviso-uno", [&](HDC dc) { bar.dibujarAviso(dc, 790, 66); });
    CHECK(bar.avisoSi.Width && bar.avisoOcultar.Width && bar.actions.empty());
    state.generation = 2;
    state.quien = L"222 333 444 · RECEPCIÓN";
    bar.people.push_back(state);
    state.generation = 3;
    state.quien = L"333 444 555 · ADMINISTRACIÓN";
    bar.people.push_back(state);
    render(790, 188, L"053-barra", [&](HDC dc) { bar.dibujarAviso(dc, 790, 188); });
    CHECK(bar.actions.size() == 9 && bar.avisoSi.Width && !bar.avisoOcultar.Width);
    for (size_t i = 0; i < 3; ++i) {
        const auto& button = bar.actions[i*3];
        CHECK(button.id == i + 1 && button.type == 1 && button.box.GetBottom() <= 188);
    }
}
}  // namespace

int main(int argc, char** argv) {
    previews = argc == 2 && !std::strcmp(argv[1], "--preview");
    GdiplusStartupInput input;
    ULONG_PTR token = 0;
    CHECK(GdiplusStartup(&token, &input, nullptr) == Ok);
    WNDCLASSW wc{};
    wc.lpfnWndProc = procedimiento;
    wc.hInstance = GetModuleHandleW(nullptr);
    wc.lpszClassName = L"KairosRemote.PruebaUI";
    CHECK(RegisterClassW(&wc));
    g_principal = CreateWindowExW(0, wc.lpszClassName, L"", WS_POPUP | WS_CLIPCHILDREN, 0, 0, 1366, 715,
                                  nullptr, nullptr, wc.hInstance, nullptr);
    CHECK(g_principal);
    {
        SessionUI ui;
        ChatReminder reminder;
        CHECK(!reminder.due(600000));
        reminder.received(100);
        reminder.received(200);
        CHECK(!reminder.due(300099) && reminder.due(300100) && !reminder.due(600099) && reminder.due(600100));
        reminder.stop();
        CHECK(!reminder.due(1000000));
        auto& chat = ui.chat;
        chat.peer = 111222333;
        chat.name = L"Estudio Sur";
        chat.sender = L"Vos · Recepción";
        HWND dialog = CreateDialogParamW(wc.hInstance, MAKEINTRESOURCEW(200), nullptr, ChatWindow::proc,
                                          reinterpret_cast<LPARAM>(&chat));
        CHECK(dialog && SendDlgItemMessageW(dialog, 202, EM_GETLIMITTEXT, 0, 0) == 4000);
        CHECK(ChatWindow::count(L"Hola 😀") == 6);
        chat.destroy();
        chat.lines = {{L"Hola, soy Ana de soporte. ¿Te viene bien que me conecte ahora?", L"30/12/2026", L"16:58", false},
                      {L"¡Hola! Mañana a primera hora, por favor.", L"30/12/2026", L"17:02", true},
                      {L"Buenos días. Ya puedo revisar la impresora.", L"31/12/2026", L"09:04", false},
                      {L"Perfecto, ya cerré la planilla. Podés entrar.", L"31/12/2026", L"09:05", true}};
        {   // 055: quien recibe ve solo el nombre elegido y la marca de verificado; sin marca, el ID y el aviso.
            ChatWindow received = chat;
            received.receiver = true;
            received.generation = 0;
            received.name = L"Ana de Soporte";
            for (int verifiedCase = 1; verifiedCase >= 0; --verifiedCase) {
                received.verified = verifiedCase == 1;
                CHECK(received.title() == L"Mensaje de Ana de Soporte");
                render(800, 600, verifiedCase ? L"055-chat-verificado" : L"055-chat-sin-verificar", [&](HDC dc) {
                    received.paint(dc, 800.f, 600.f, 1.f);
                    CHECK(received.connect.Width == 0);
                });
            }
            ChatWindow technician = chat;
            technician.receiver = technician.assisted = false;
            CHECK(technician.title() == L"Chat · 111 222 333 · Estudio Sur");  // el técnico sigue viendo el ID
        }
        for (int i = 0; i < 3; ++i) {
            const int w = i == 1 ? 800 : 1366, h = i == 1 ? 600 : 715;
            const std::wstring suffix = i == 0 ? L"1366" : i == 1 ? L"800" : L"150";
            if (i == 2) chat.lines.erase(chat.lines.begin());
            chat.receiver = i == 1;
            chat.generation = i == 2 ? 4 : 0;
            render(w,h,L"055-chat-" + suffix, [&](HDC dc) {
                chat.paint(dc, static_cast<REAL>(w), static_cast<REAL>(h), i == 2 ? 1.5f : 1.f);
                CHECK(chat.send.X > chat.input.GetRight() && chat.send.GetRight() < w);
                CHECK((chat.connect.Width > 0) == (i == 0));
            });
            RemoteSettings panel;
            kr_msg_settings demo{};
            demo.op = KR_SETTINGS_VALUES;
            for (int k = 1; k <= 17; ++k) addSetting(demo,k,k == 2 || k == 7 ? 1 : 0);
            strcpy_s(demo.detail, kr_version());
            strcpy_s(demo.name, "Estudio Sur");
            panel.receive(demo);
            panel.section = i == 1 ? Display : i == 2 ? About : General;
            if (i == 1) panel.draft[15] = 4;
            render(w,h,L"055-ajustes-remotos-" + suffix,[&](HDC dc) {
                panel.paint(dc,static_cast<REAL>(w),static_cast<REAL>(h),i == 2 ? 1.5f : 1.f,L"111 222 333 · Estudio Sur");
                CHECK(panel.nav[Account].Width == 0 && panel.nav[About].GetBottom() < h);
                CHECK(panel.fields[0].X > panel.nav[General].GetRight());
                CHECK(panel.fields[1].GetRight() < w && panel.fields[1].GetBottom() < h);
                CHECK(panel.dirty() == (i == 1));
                if (panel.dirty()) CHECK(panel.changes().size == 2 && panel.changes().pairs[0] == 15);
            });
        }
        {   // 055, decisión del propietario: Seguridad e inicio con Windows se aplican desde la sesión;
            // la contraseña de acceso va aparte (ACCESS) y la instalación solo se informa.
            RemoteSettings panel;
            kr_msg_settings demo{};
            demo.op = KR_SETTINGS_VALUES;
            for (int k = 1; k <= 17; ++k) addSetting(demo,k,k == 2 || k == 7 || k == 8 ? 1 : 0);
            strcpy_s(demo.detail, kr_version());
            panel.receive(demo);
            panel.section = Security;
            panel.draft[3] = 1;
            panel.draft[7] = 0;
            panel.draft[2] = 0;  // nunca viaja en APPLY
            render(1366,715,L"055-ajustes-remotos-seguridad",[&](HDC dc) {
                panel.paint(dc,1366.f,715.f,1.f,L"111 222 333 · Estudio Sur");
                for (int f = 0; f < 4; ++f) CHECK(panel.fields[f].Width > 0 && panel.fields[f].GetBottom() < 715);
            });
            const auto m = panel.changes();
            CHECK(m.op == KR_SETTINGS_APPLY && m.size == 4 && m.pairs[0] == 3 && m.pairs[1] == 1 && m.pairs[2] == 7);
            uint8_t buf[KR_MAX_SETTINGS_PAYLOAD];
            size_t n = 0;
            kr_msg_settings wire = m;
            wire.session_id[0] = 1;
            CHECK(kr_msg_encode_settings(&wire, buf, sizeof buf, &n) == KR_OK);
        }
        HWND progress = CreateDialogParamW(wc.hInstance, MAKEINTRESOURCEW(210), g_principal, SessionUI::progressProc, reinterpret_cast<LPARAM>(&ui));
        CHECK(progress && GetDlgItem(progress, 215));
        CHECK(ui.progressText({L"uno", L"Enviando", 200, 100, 1, GetTickCount64()}).find(L"50%") != std::wstring::npos);
        DestroyWindow(progress);
        HWND note = CreateDialogParamW(wc.hInstance, MAKEINTRESOURCEW(220), g_principal, noteProc, 0);
        CHECK(note && SendDlgItemMessageW(note, 222, EM_GETLIMITTEXT, 0, 0) == 2000);
        DestroyWindow(note);
        {   // 058: confirmación con el diseño de Kairos.
            KairosAsk ask;
            ask.title = L"Cortar la conexión";
            ask.text = L"¿Cortar la conexión con PC COBRANZAS? Vas a dejar de ver y controlar ese equipo.";
            ask.buttons = {L"Cancelar", L"Cortar la conexión"};
            ask.danger = true;
            HWND window = CreateDialogParamW(wc.hInstance, MAKEINTRESOURCEW(230), nullptr, KairosAsk::proc,
                                             reinterpret_cast<LPARAM>(&ask));
            CHECK(window);
            render(480, 210, L"058-confirmar", [&](HDC dc) {
                ask.paint(dc, 480.f, 210.f);
                CHECK(ask.boxes.size() == 2 && ask.boxes[0].GetRight() < ask.boxes[1].X && ask.boxes[1].GetRight() <= 480);
            });
            DestroyWindow(window);
        }
        {   // 056: registro de la asistencia con etiquetas rápidas.
            NotePrompt prompt;
            prompt.device = L"PC COBRANZAS";
            prompt.title = L"Registro de la asistencia · PC COBRANZAS";
            prompt.when = L"Sesión finalizada el 31/12/2026 a las 18:30  ·  ID 242 000 944";
            NoteWindow record;
            record.prompt = &prompt;
            HWND window = CreateDialogParamW(wc.hInstance, MAKEINTRESOURCEW(220), nullptr, NoteWindow::proc,
                                             reinterpret_cast<LPARAM>(&record));
            CHECK(window && record.composed().empty());
            record.selected[3] = record.selected[4] = true;
            SetDlgItemTextW(window, 222, L"Se reinstaló el controlador de la impresora.");
            CHECK(record.composed() == L"[Impresora, Red / Internet]\r\nSe reinstaló el controlador de la impresora.");
            render(600, 460, L"056-registro", [&](HDC dc) {
                record.paint(dc, 600.f, 460.f);
                CHECK(record.save.GetRight() <= 600 && record.field.GetBottom() < record.save.Y);
                for (const auto& tag : record.tags) CHECK(tag.GetRight() <= 600 && tag.Y > 100);
            });
            DestroyWindow(window);
        }
    }
    destinationPassword = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_PASSWORD | ES_AUTOHSCROLL,
                                          0, 0, 0, 0, g_principal, nullptr, nullptr, nullptr);
    CHECK(destinationPassword);
    oldEdit = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(destinationPassword, GWLP_WNDPROC,
                                                         reinterpret_cast<LONG_PTR>(homeEditProc)));
    SendMessageW(destinationPassword, EM_SETPASSWORDCHAR, L'•', 0);
    g_config.url_texto = L"https://localhost";
    if (GetEnvironmentVariableW(L"KR_MEDIR_INICIO", nullptr, 0)) {  // medición manual del costo de cada tecla (entrada 043)
        for (const SIZE size : {SIZE{1920,1040}, SIZE{3840,2100}}) {
            measurePage("inicio", size.cx, size.cy, Vista{});
            LARGE_INTEGER f, a0, a1;
            QueryPerformanceFrequency(&f);
            QueryPerformanceCounter(&a0);
            for (int i = 0; i < 10; ++i) render(size.cx, size.cy, L"medir", [&](HDC dc) {
                if (GetEnvironmentVariableW(L"KR_MEDIR_RECORTE", nullptr, 0)) IntersectClipRect(dc, 1200, 420, 1760, 520);
                dibujar(dc, size.cx, size.cy);
            });
            QueryPerformanceCounter(&a1);
            std::printf("inicio %ldx%ld: %.1f ms por dibujo\n", size.cx, size.cy, (a1.QuadPart - a0.QuadPart) * 100.0 / f.QuadPart);
        }
    }
    for (const SIZE size : {SIZE{1366,715}, SIZE{820,620}, SIZE{380,700}, SIZE{360,380}}) {
        const int w = size.cx, h = size.cy;
        settingsOpen = false;
        SetWindowTextW(destinationPassword, w == 820 ? L"prueba larga para el visor" : L"");
        render(w, h, L"inicio-" + std::to_wstring(w), [&](HDC dc) {
            dibujar(dc, w, h);
            RECT bounds{};
            GetWindowRect(destinationPassword, &bounds);
            MapWindowPoints(nullptr, g_principal, reinterpret_cast<POINT*>(&bounds), 2);
            CHECK(bounds.right <= homeEye.X && bounds.top >= passwordBox.Y - 1 && bounds.bottom <= passwordBox.GetBottom());
            const int saved = SaveDC(dc);
            SetViewportOrgEx(dc, bounds.left, bounds.top, nullptr);
            IntersectClipRect(dc, 0, 0, bounds.right - bounds.left, bounds.bottom - bounds.top);
            CHECK(SendMessageW(destinationPassword, EM_GETPASSWORDCHAR, 0, 0) == L'•');
            CHECK((GetWindowTextLengthW(destinationPassword) != 0) == (w == 820));
            SendMessageW(destinationPassword, WM_PRINT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT | PRF_ERASEBKGND);
            RestoreDC(dc, saved);
        });
        CHECK(entryBox.X == passwordBox.X && entryBox.Width == passwordBox.Width &&
              entryBox.Height == passwordBox.Height && passwordBox.Y >= entryBox.GetBottom());
        CHECK(passwordBox.GetBottom() <= requestBox.Y && requestBox.GetBottom() <= h);
        CHECK(prechatBox.Width > 0 && prechatBox.GetRight() < requestBox.X);
        CHECK(hitTest(prechatBox.X+2, prechatBox.Y+2) == 18);
        settingsOpen = true;
        for (selected = 0; selected < SectionCount; ++selected) {
            render(w, h, L"ajustes-" + std::to_wstring(w) + L"-" + std::to_wstring(selected),
                   [&](HDC dc) { dibujar(dc, w, h); });
            for (const auto& box : fieldBox) CHECK(box.GetBottom() <= h && box.GetRight() <= w);
            if (selected == About) {  // entrada 054: el historial entra en la ventana y marca la versión actual
                CHECK(!history.lines.empty() && history.visible > 0);
                CHECK(history.card.GetBottom() <= h + 1 && history.card.GetRight() <= w + 1);
                for (int i = 0; i < history.visible; ++i) CHECK(history.row(i).GetBottom() <= history.card.GetBottom() + 1);
                bool current = false;
                for (const auto& line : history.lines) current = current || (line.heading && line.current);
                CHECK(current);
            }
        }
    }
    testChangelog();
    for (auto mode : {DialogMode::Access, DialogMode::Install, DialogMode::Account}) dialog_test(mode);
    dialog_test(DialogMode::Access, true);
    testPreferences();
    testPaste();
    testDevicePage();
    registrarVentanasSesion(wc.hInstance);
    testTabs();
    cargar_icono(wc.hInstance);
    testManager();
    delete icono;
    icono = nullptr;
    if (datosIcono) datosIcono->Release();
    {  // Entrada 050: con el ícono en la bandeja, cerrar oculta la ventana y la app sigue conectada.
        discardPreferences();
        settingsOpen = false;
        ShowWindow(g_principal, SW_SHOWNOACTIVATE);
        enBandeja = true;
        SendMessageW(g_principal, WM_CLOSE, 0, 0);
        CHECK(IsWindow(g_principal) && !IsWindowVisible(g_principal));
        groups[Security].fields[closeToTrayField].value = 0;  // con la opción apagada, cerrar sale
        ShowWindow(g_principal, SW_SHOWNOACTIVATE);
        enBandeja = false;
    }
    DestroyWindow(g_principal);
    if (homeFont) DeleteObject(homeFont);
    GdiplusShutdown(token);
    std::printf("OK: Inicio, pegar ID, Ajustes con borrador, nombre, Mis equipos y seis cuadros de diálogo\n");
}
