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

void dialog_test(DialogMode mode, bool remote = false) {
    DialogState state{mode, 0};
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
    } else if (mode == DialogMode::Access) {
        CHECK(!IsWindowEnabled(GetDlgItem(window, 102)));
        SendMessageW(window, WM_COMMAND, 101, 0);
        CHECK(state.enabled && IsWindowEnabled(GetDlgItem(window, 102)));
        CHECK(!submitDialog(window, state) && state.error);
        state.error = nullptr;
    }
    if (mode != DialogMode::Install) {
        CHECK(state.fields[0].GetBottom() < state.fields[1].Y);
        CHECK(SendDlgItemMessageW(window, 103, EM_GETPASSWORDCHAR, 0, 0) == L'•');
        SendMessageW(window, WM_COMMAND, 105, 0);
        CHECK(!SendDlgItemMessageW(window, 103, EM_GETPASSWORDCHAR, 0, 0));
        SendMessageW(window, WM_COMMAND, 105, 0);
        if (mode == DialogMode::Account) CHECK(!submitDialog(window, state) && state.error);
    }
    RECT r{};
    GetClientRect(window, &r);
    render(r.right, r.bottom, remote ? L"dialog-equipo" : L"dialog-" + std::to_wstring(static_cast<int>(mode)), [&](HDC dc) {
        paintDialog(dc, static_cast<REAL>(r.right), static_cast<REAL>(r.bottom), state);
        for (int id : {101, 104, 105, IDOK, IDCANCEL}) {
            HWND child = GetDlgItem(window, id);
            if (!(GetWindowLongW(child, GWL_STYLE) & WS_VISIBLE)) continue;
            RECT bounds{};
            GetWindowRect(child, &bounds);
            MapWindowPoints(nullptr, window, reinterpret_cast<POINT*>(&bounds), 2);
            CHECK(bounds.left >= 0 && bounds.right <= r.right && bounds.bottom <= r.bottom);
            const int saved = SaveDC(dc);
            SetViewportOrgEx(dc, bounds.left, bounds.top, nullptr);
            IntersectClipRect(dc, 0, 0, bounds.right - bounds.left, bounds.bottom - bounds.top);
            SendMessageW(child, WM_PRINTCLIENT, reinterpret_cast<WPARAM>(dc), PRF_CLIENT);
            RestoreDC(dc, saved);
        }
    });
    DestroyWindow(window);
    if (state.font) DeleteObject(state.font);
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

void testDevicePage() {
    CHECK(elapsedText(0) == L"menos de un minuto" && elapsedText(60) == L"1 minuto");
    CHECK(elapsedText(3599) == L"59 minutos" && elapsedText(3600) == L"1 hora");
    CHECK(elapsedText(10800) == L"3 horas" && elapsedText(86400) == L"1 día");
    CHECK(elapsedText(172800) == L"2 días" && elapsedText(2592000) == L"1 mes");
    CHECK(elapsedText(5184000) == L"2 meses" && elapsedText(31536000) == L"1 año");
    CHECK(elapsedText(63072000) == L"2 años");
    Vista view;
    view.account = L"soporte.demo";
    view.estado = Estado::EnLinea;
    page = 2;
    settingsOpen = false;
    devices.active = true;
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
    deviceDpi = 1.5f;
    render(800, 600, L"equipos-800-dpi150", [&](HDC dc) { dibujar(dc, 800, 600, &view); });
    CHECK(!devices.rows.empty() && devices.rows.back().box.GetBottom() <= devices.next.Y);
    deviceDpi = 0;
    devices.list.clear();
    devices.loading = true;
    render(800, 600, L"equipos-cargando", [&](HDC dc) { dibujar(dc, 800, 600, &view); });
    CHECK(devices.rows.empty() && devices.login.Width == 0);
    devices.loading = false;
    render(800, 600, L"equipos-vacio", [&](HDC dc) { dibujar(dc, 800, 600, &view); });
    CHECK(devices.rows.empty() && devices.login.Width == 0);
    devices.error = deviceError(kr_device_reply{});
    render(800, 600, L"equipos-error", [&](HDC dc) { dibujar(dc, 800, 600, &view); });
    CHECK(devices.rows.empty() && devices.login.Width == 0);
    view.account.clear();
    render(800, 600, L"equipos-sin-cuenta", [&](HDC dc) { dibujar(dc, 800, 600, &view); });
    CHECK(devices.login.Width > 0 && devices.rows.empty());
    leaveDevices(g_principal);
    page = 0;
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
    destinationPassword = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_PASSWORD | ES_AUTOHSCROLL,
                                          0, 0, 0, 0, g_principal, nullptr, nullptr, nullptr);
    CHECK(destinationPassword);
    oldEdit = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(destinationPassword, GWLP_WNDPROC,
                                                         reinterpret_cast<LONG_PTR>(homeEditProc)));
    SendMessageW(destinationPassword, EM_SETPASSWORDCHAR, L'•', 0);
    g_config.url_texto = L"https://localhost";
    if (GetEnvironmentVariableW(L"KR_MEDIR_INICIO", nullptr, 0)) {  // medición manual del costo de cada tecla (entrada 043)
        for (const SIZE size : {SIZE{1920,1040}, SIZE{3840,2100}}) {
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
        settingsOpen = true;
        for (selected = 0; selected < SectionCount; ++selected) {
            render(w, h, L"ajustes-" + std::to_wstring(w) + L"-" + std::to_wstring(selected),
                   [&](HDC dc) { dibujar(dc, w, h); });
            for (const auto& box : fieldBox) CHECK(box.GetBottom() <= h && box.GetRight() <= w);
        }
    }
    for (auto mode : {DialogMode::Access, DialogMode::Install, DialogMode::Account}) dialog_test(mode);
    dialog_test(DialogMode::Access, true);
    testPaste();
    testDevicePage();
    DestroyWindow(g_principal);
    if (homeFont) DeleteObject(homeFont);
    GdiplusShutdown(token);
    std::printf("OK: Inicio, pegar ID, Ajustes, Mis equipos y cuatro cuadros de diálogo\n");
}
