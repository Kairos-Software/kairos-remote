// Entrada 052. Se incluye en sesion.cpp. Todos los cambios de sesión usan g->cs.
bool queue_desktop(uint8_t type, kr_msg_desktop m) {
    std::memcpy(m.session_id, g->sesion, sizeof m.session_id);
    uint8_t buf[KR_MAX_DESKTOP_PAYLOAD];
    size_t n = 0;
    if (kr_msg_encode_desktop(type, &m, buf, sizeof buf, &n) != KR_OK) return false;
    encolar(armar_trama(type, buf, n));
    return true;
}

void desktop_result(uint8_t type, uint32_t op) {
    kr_msg_desktop reply{};
    reply.op = op;
    queue_desktop(type, reply);
}

#ifndef KAIROS_TEST_CAPTURE
BOOL CALLBACK collect_screen(HMONITOR monitor, HDC, LPRECT, LPARAM context) {
    auto& list = *reinterpret_cast<kr_msg_desktop*>(context);
    MONITORINFO info{sizeof info};
    if (list.count >= KR_MAX_MONITORS || !GetMonitorInfoW(monitor, &info)) return FALSE;
    const RECT& r = info.rcMonitor;
    list.monitors[list.count] = {r.left, r.top, r.right, r.bottom};
    if (info.dwFlags & MONITORINFOF_PRIMARY) std::swap(list.monitors[0], list.monitors[list.count]);
    ++list.count;
    return TRUE;
}
#endif

void refresh_screens() {
    auto& list = g->vista.screens;
    const uint32_t revision = list.revision + 1;
    list = {};
    list.revision = revision ? revision : 1;
    list.op = KR_MONITOR_LIST;
    list.selected = 1;
#ifdef KAIROS_TEST_CAPTURE
    list.monitors[0] = {0, 0, 1280, 720};
    list.monitors[1] = {-1280, -80, 0, 640};
    list.count = 2;
    g->desktop = {-1280, -80, 1280, 720};
#else
    g->desktop = virtual_desktop();
    if (!EnumDisplayMonitors(nullptr, nullptr, collect_screen, reinterpret_cast<LPARAM>(&list)) || !list.count) {
        list.count = 1;
        list.monitors[0] = {0, 0, GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN)};
    }
#endif
    g->area = list.monitors[0];
    ++g->captureRevision;
    if (desktop_allowed(g->vista, KR_FRAME_MONITORS) && !queue_desktop(KR_FRAME_MONITORS, list)) {
        // Una disposición fuera de los límites del protocolo invalida la lista anterior del visor.
        list.count = 1;
        queue_desktop(KR_FRAME_MONITORS, list);
    }
}

#ifndef KAIROS_TEST_CAPTURE
// Hilo exclusivo para la cubierta y los ganchos. No espera la red, la captura ni la interfaz.
LRESULT CALLBACK privacy_keyboard(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && !(reinterpret_cast<KBDLLHOOKSTRUCT*>(lp)->flags & LLKHF_INJECTED)) return 1;
    return CallNextHookEx(nullptr, code, wp, lp);
}
LRESULT CALLBACK privacy_mouse(int code, WPARAM wp, LPARAM lp) {
    if (code == HC_ACTION && !(reinterpret_cast<MSLLHOOKSTRUCT*>(lp)->flags & LLMHF_INJECTED)) return 1;
    return CallNextHookEx(nullptr, code, wp, lp);
}

BOOL CALLBACK privacy_text(HMONITOR, HDC dc, LPRECT area, LPARAM) {
    RECT title = *area;
    title.bottom -= 24;
    DrawTextW(dc, L"Un técnico está trabajando en este equipo", -1, &title,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    RECT exitHint = *area;
    exitHint.top += 24;
    DrawTextW(dc, L"Para salir, presioná Ctrl+Alt+Supr", -1, &exitHint,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    return TRUE;
}

LRESULT CALLBACK privacy_window(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    if (msg == WM_PAINT) {
        PAINTSTRUCT paint{};
        HDC dc = BeginPaint(hwnd, &paint);
        FillRect(dc, &paint.rcPaint, static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH)));
        SetTextColor(dc, RGB(255, 255, 255));
        SetBkMode(dc, TRANSPARENT);
        SelectObject(dc, GetStockObject(DEFAULT_GUI_FONT));
        EnumDisplayMonitors(dc, nullptr, privacy_text, 0);
        EndPaint(hwnd, &paint);
        return 0;
    }
    if (msg == WM_NCHITTEST) return HTTRANSPARENT;
    return DefWindowProcW(hwnd, msg, wp, lp);
}

template<class T> T desktop_api(const wchar_t* module, const char* name) {
    FARPROC address = GetProcAddress(GetModuleHandleW(module), name);
    T result = nullptr;
    std::memcpy(&result, &address, sizeof result);
    return result;
}

struct PrivacyCover {
    HWND window = nullptr;
    HHOOK keyboard = nullptr, mouse = nullptr;
    using GetAffinity = BOOL(WINAPI*)(HWND, DWORD*);
    GetAffinity affinity = desktop_api<GetAffinity>(L"user32.dll", "GetWindowDisplayAffinity");
    bool excluded() const {
        DWORD value = 0;
        return window && affinity && affinity(window, &value) && value == 0x11;
    }
    bool start() {
        // Antes de 2004 la llamada puede tener éxito pero producir WDA_MONITOR (imagen negra).
        auto version = desktop_api<LONG(WINAPI*)(OSVERSIONINFOW*)>(L"ntdll.dll", "RtlGetVersion");
        auto set = desktop_api<BOOL(WINAPI*)(HWND, DWORD)>(L"user32.dll", "SetWindowDisplayAffinity");
        OSVERSIONINFOW os{sizeof os};
        if (!on_user_desktop() || !version || version(&os) || os.dwBuildNumber < 19041 || !set || !affinity) return false;
        WNDCLASSW wc{};
        wc.lpfnWndProc = privacy_window;
        wc.hInstance = GetModuleHandleW(nullptr);
        wc.lpszClassName = L"KairosRemote.Privacidad";
        if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return false;
        const auto r = virtual_desktop();
        // En capas y transparente a la entrada para que los clics remotos lleguen a la aplicación de abajo.
        window = CreateWindowExW(WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_LAYERED |
                                 WS_EX_TRANSPARENT, wc.lpszClassName, L"Kairos Remote", WS_POPUP,
                                 r.left, r.top, r.right - r.left, r.bottom - r.top, nullptr, nullptr, wc.hInstance, nullptr);
        if (!window || !SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA) || !set(window, 0x11) ||
            !excluded()) return false;
        keyboard = SetWindowsHookExW(WH_KEYBOARD_LL, privacy_keyboard, wc.hInstance, 0);
        mouse = SetWindowsHookExW(WH_MOUSE_LL, privacy_mouse, wc.hInstance, 0);
        if (!keyboard || !mouse || WaitForSingleObject(g->privacyStop, 0) != WAIT_TIMEOUT) return false;
        ShowWindow(window, SW_SHOWNOACTIVATE);
        UpdateWindow(window);
        return IsWindowVisible(window) && excluded();
    }
    bool healthy() const {
        return excluded() && IsWindowVisible(window);
    }
    bool on_user_desktop() const {
        HDESK input = OpenInputDesktop(0, FALSE, DESKTOP_READOBJECTS);
        if (!input) return false;
        wchar_t active[256]{}, current[256]{};
        DWORD bytes = 0;
        const bool same = GetUserObjectInformationW(input, UOI_NAME, active, sizeof active, &bytes) &&
            GetUserObjectInformationW(GetThreadDesktop(GetCurrentThreadId()), UOI_NAME, current, sizeof current, &bytes) &&
            !std::wcscmp(active, current);
        CloseDesktop(input);
        return same;
    }
    ~PrivacyCover() {
        if (keyboard) UnhookWindowsHookEx(keyboard);
        if (mouse) UnhookWindowsHookEx(mouse);
        if (window) DestroyWindow(window);
    }
};

#else
// El relay de prueba ejecuta la vigilancia real sin tocar pantalla, teclado ni mouse.
struct PrivacyCover {
    bool start() const { return test_privacy_available(); }
    bool healthy() const { return true; }
    bool on_user_desktop() const { return true; }
};
#endif

unsigned __stdcall privacy_worker(void*) {
    bool available = false;
    {
        PrivacyCover cover;
        available = cover.start();
        bool reported = false;
        DWORD last = GetTickCount();
        while (available && !privacy_expired(GetTickCount(), last) &&
               WaitForSingleObject(g->privacyStop, 0) == WAIT_TIMEOUT) {
            // SendInput puede estar esperando un gancho de este hilo mientras tiene tomado g->cs.
            if (TryEnterCriticalSection(&g->cs)) {
                const bool allowed = g->vista.rol == Rol::Compartiendo && desktop_allowed(g->vista, KR_FRAME_PRIVACY) &&
                                     g->config.options.privacyMode && WaitForSingleObject(g->privacyStop, 0) == WAIT_TIMEOUT;
                last = g->privacyLast;
                if (allowed && !reported) {
                    desktop_result(KR_FRAME_PRIVACY, KR_PRIVACY_ON);
                    reported = true;
                }
                LeaveCriticalSection(&g->cs);
                if (!allowed || privacy_expired(GetTickCount(), last)) break;
            }
            MsgWaitForMultipleObjects(1, &g->privacyStop, FALSE, 50, QS_ALLINPUT);
            MSG msg{};
            for (int i = 0; i < 32 && PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE); ++i)
                DispatchMessageW(&msg);
            available = cover.healthy();
            // El escritorio seguro (Ctrl+Alt+Supr, bloqueo o UAC) cancela el modo.
            if (!cover.on_user_desktop()) break;
        }
    }
    Bloqueo lock(&g->cs);
    // La cubierta y los ganchos ya se liberaron. Una reactivación puede llegar apenas
    // se envía OFF, antes de que Windows señale el fin del hilo.
    g->privacyRunning = false;
    if (g->vista.rol == Rol::Compartiendo && desktop_allowed(g->vista, KR_FRAME_PRIVACY)) {
        const bool stopped = WaitForSingleObject(g->privacyStop, 0) == WAIT_OBJECT_0;
        desktop_result(KR_FRAME_PRIVACY, !g->config.options.privacyMode ? KR_PRIVACY_DENIED :
                       available || stopped ? KR_PRIVACY_OFF : KR_PRIVACY_UNAVAILABLE);
    }
    return 0;
}

void privacy_request(uint32_t op) {
    if (op == KR_PRIVACY_DISABLE) {
        SetEvent(g->privacyStop);
        if (!g->privacyRunning)
            desktop_result(KR_FRAME_PRIVACY, KR_PRIVACY_OFF);
        return;
    }
    if (op != KR_PRIVACY_ENABLE && op != KR_PRIVACY_KEEPALIVE) return;
    g->privacyLast = GetTickCount();
    if (op == KR_PRIVACY_KEEPALIVE) return;  // nunca vuelve a activar el modo
    if (!g->config.options.privacyMode) {
        desktop_result(KR_FRAME_PRIVACY, KR_PRIVACY_DENIED);
        return;
    }
    if (g->privacyRunning) return;
    if (g->privacyThread) CloseHandle(g->privacyThread);
    ResetEvent(g->privacyStop);
    g->privacyThread = reinterpret_cast<HANDLE>(_beginthreadex(nullptr, 0, privacy_worker, nullptr, 0, nullptr));
    g->privacyRunning = g->privacyThread != nullptr;
    if (g->privacyRunning) return;
    desktop_result(KR_FRAME_PRIVACY, KR_PRIVACY_UNAVAILABLE);
}

void receive_desktop(uint8_t type, const kr_msg_desktop& m) {
    auto& state = g->vista;
    if (!desktop_allowed(state, type) || std::memcmp(m.session_id, g->sesion, sizeof m.session_id)) return;
    if (state.rol == Rol::Viendo) {
        if (m.op == KR_MONITOR_LIST) state.screens = m;
        else if (m.op >= KR_PRIVACY_OFF && m.op <= KR_PRIVACY_DENIED) state.privacy = m.op;
        else if (m.op < KR_SYSTEM_LOCKED) return;
        PostMessageW(g->ventana, g->mensaje, 100 + m.op, static_cast<LPARAM>(state.generation));
        return;
    }
    if (type == KR_FRAME_MONITORS) {
        if (m.op != KR_MONITOR_SELECT || !valid_selection(state.screens, m.selected, m.revision)) return;
        if (state.screens.selected != m.selected) {
            g->injected.release(inject);
            g->deferredInput.clear();
            state.screens.selected = m.selected;
            g->area = m.selected ? state.screens.monitors[m.selected - 1] : g->desktop;
            ++g->captureRevision;
        }
        queue_desktop(type, state.screens);
    } else if (type == KR_FRAME_PRIVACY) {
        privacy_request(m.op);
    } else if (m.op == KR_SYSTEM_LOCK || m.op == KR_SYSTEM_LOGOFF) {
        SetEvent(g->privacyStop);
        bool ok = false;
#ifndef KAIROS_TEST_CAPTURE
        ok = (m.op == KR_SYSTEM_LOCK ? LockWorkStation() : ExitWindowsEx(EWX_LOGOFF, 0)) != FALSE;
#endif
        desktop_result(type, !ok ? KR_SYSTEM_FAILED : m.op == KR_SYSTEM_LOCK ? KR_SYSTEM_LOCKED : KR_SYSTEM_LOGGING_OFF);
    }
}
