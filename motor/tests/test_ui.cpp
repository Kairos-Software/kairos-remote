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

void dialog_test(DialogMode mode) {
    DialogState state{mode, 0};
    HWND window = CreateDialogParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(100), g_principal,
                                      dialogProc, reinterpret_cast<LPARAM>(&state));
    CHECK(window);
    if (mode == DialogMode::Access) {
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
    render(r.right, r.bottom, L"dialog-" + std::to_wstring(static_cast<int>(mode)), [&](HDC dc) {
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
    DestroyWindow(g_principal);
    if (homeFont) DeleteObject(homeFont);
    GdiplusShutdown(token);
    std::printf("OK: Inicio, Ajustes y tres cuadros de diálogo\n");
}
