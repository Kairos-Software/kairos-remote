// Pestañas de técnico. Inicio tiene id cero y no pertenece a la lista de sesiones.
struct SessionTab {
    uint32_t id, code;
    std::wstring name, reason;
    Rol role;
    // 055: contraseña con la que se pidió la sesión. Si el equipo la acepta, se guarda en el panel (cifrada)
    // para poder consultarla después; se borra de la memoria al guardarla o al terminar.
    std::string secret;
};
void wipeSecret(std::string& secret) {
    if (!secret.empty()) SecureZeroMemory(&secret[0], secret.size());
    secret.clear();
}
std::vector<SessionTab> tabs;
uint32_t activeTab = 0;
int firstTab = 0;
int homeOffset = 0;  // solo durante el dibujo del contenido de Inicio
REAL tabDpi = 0;
RectF reconnectBox, closeTabBox;

struct TabSlot { uint32_t id; RectF box, close; };
struct TabLayout {
    RectF home, previous, next;
    std::vector<TabSlot> slots;
    int first = 0;
    REAL height = 0;
};
enum class TabAction { None, Select, Close, Previous, Next };
struct TabHit { TabAction action; uint32_t id; };

int tabIndex(uint32_t id) {
    for (size_t i = 0; i < tabs.size(); ++i) if (tabs[i].id == id) return static_cast<int>(i);
    return -1;
}

REAL tabScale(int width) {
    return std::min(tabDpi ? tabDpi : escalaDe(g_principal), std::max(1, width) / 318.f);
}

int stripHeight(int width) {
    return pantallaCompleta ? 0 : static_cast<int>(54 * tabScale(width) + .5f);
}

TabLayout layoutTabs(REAL width, REAL u, int first, uint32_t reveal) {
    TabLayout out;
    if (width <= 0 || u <= 0) return out;
    u = std::min(u, width / 318.f);
    out.height = 54 * u;
    const REAL gap = 5 * u, pad = 8 * u;
    const REAL home = (width < 540 * u ? 48.f : 114.f) * u;
    out.home = RectF(pad, gap, home, out.height - 2 * gap);
    if (tabs.empty()) return out;
    REAL x = out.home.GetRight() + gap;
    const int count = static_cast<int>(tabs.size());
    const REAL minimum = 148 * u;
    REAL space = width - x - pad + gap;
    if (space < count * (minimum + gap)) {
        out.previous = RectF(x, gap, 32 * u, out.home.Height);
        out.next = RectF(width - pad - 32 * u, gap, 32 * u, out.home.Height);
        x = out.previous.GetRight() + gap;
        space = out.next.X - x;
    }
    const int capacity = std::clamp(static_cast<int>(space / (minimum + gap)), 1, count);
    first = std::clamp(first, 0, count - capacity);
    const int selectedIndex = tabIndex(reveal);
    if (selectedIndex >= 0) first = std::clamp(first, selectedIndex - capacity + 1, selectedIndex);
    out.first = first;
    const REAL w = std::min(226 * u, space / capacity - gap);
    for (int i = 0; i < capacity; ++i, x += w + gap) {
        const RectF r(x, gap, w, out.home.Height);
        out.slots.push_back({tabs[first + i].id, r, RectF(r.GetRight() - 32*u, r.Y, 32*u, r.Height)});
    }
    return out;
}

TabHit hitTab(const TabLayout& layout, REAL x, REAL y) {
    if (layout.home.Contains(x, y)) return {TabAction::Select, 0};
    if (layout.previous.Contains(x, y)) return {TabAction::Previous, 0};
    if (layout.next.Contains(x, y)) return {TabAction::Next, 0};
    for (const auto& slot : layout.slots) {
        if (slot.close.Contains(x, y)) return {TabAction::Close, slot.id};
        if (slot.box.Contains(x, y)) return {TabAction::Select, slot.id};
    }
    return {TabAction::None, 0};
}

std::wstring tabName(uint32_t code, const std::wstring& alias, const std::wstring& name) {
    return !alias.empty() ? alias : !name.empty() ? name : formatear_codigo(code);
}

void drawStrip(HDC dc, int width, REAL u) {
    if (pantallaCompleta) return;
    const auto layout = layoutTabs(static_cast<REAL>(width), u, firstTab, 0);
    firstTab = layout.first;
    Graphics gr(dc);
    gr.SetSmoothingMode(SmoothingModeAntiAlias);
    gr.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    SolidBrush backgroundBrush(rgb(0x040a16));
    gr.FillRectangle(&backgroundBrush, 0, 0, width, static_cast<int>(std::ceil(layout.height)));
    auto surface = [&](RectF r, bool active) {
        tarjetaVidrio(gr, r, 9 * u, active ? accent() : 0x34577a, active);
        if (active) {
            LinearGradientBrush bar(r, rgb(0x00ffff), rgb(0x1f6fff), LinearGradientModeHorizontal);
            gr.FillRectangle(&bar, r.X + 10*u, r.GetBottom() - 2*u, r.Width - 20*u, 2*u);
        }
    };
    const auto& home = layout.home;
    surface(home, !activeTab);
    dibujarIcono(gr, IcoInicio, home.X + 14*u, home.Y + 12*u, 20*u, !activeTab ? accent() : kTenue);
    if (home.Width > 60*u) texto(gr, L"Inicio", L"Segoe UI", FontStyleBold, 14*u, kTexto,
        RectF(home.X + 43*u, home.Y, home.Width - 45*u, home.Height), StringAlignmentNear);
    for (const auto& slot : layout.slots) {
        const auto& tab = tabs[tabIndex(slot.id)];
        const auto& r = slot.box;
        surface(r, slot.id == activeTab);
        SolidBrush dot(rgb(tab.role == Rol::Viendo ? kVerde : tab.role == Rol::Pidiendo ? kAmbar : kRojo));
        gr.FillEllipse(&dot, r.X + 10*u, r.Y + 18*u, 8*u, 8*u);
        const auto code = formatear_codigo(tab.code);
        const bool named = tab.name != code;
        const REAL x = r.X + 25*u, w = slot.close.X - x;
        texto(gr, tab.name, L"Segoe UI", FontStyleBold, 13*u, kTexto,
              RectF(x, r.Y + (named ? 2*u : 0), w, named ? 22*u : r.Height), StringAlignmentNear, true);
        if (named) texto(gr, code, L"Segoe UI", FontStyleRegular, 11.5f*u, kTenue,
                         RectF(x, r.Y + 21*u, w, 20*u), StringAlignmentNear, true);
        dibujarIcono(gr, IcoCruz, slot.close.X + 7*u, r.Y + 13*u, 18*u, kTenue);
    }
    if (layout.previous.Width) {
        dibujarIcono(gr, IcoBack, layout.previous.X + 6*u, 17*u, 20*u, firstTab ? kTexto : kTenue);
        dibujarIcono(gr, IcoFlecha, layout.next.X + 6*u, 17*u, 20*u,
                     firstTab + layout.slots.size() < tabs.size() ? kTexto : kTenue);
    }
}

void drawWaiting(HDC dc, int width, int height, const SessionTab& tab, REAL u) {
    const REAL top = static_cast<REAL>(stripHeight(width));
    const REAL w = static_cast<REAL>(width), h = height - top;
    Graphics gr(dc);
    gr.SetSmoothingMode(SmoothingModeAntiAlias);
    gr.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
    drawBackground(gr, w, static_cast<REAL>(height), u);
    const REAL cw = std::min(530*u, w - 24*u), x = (w - cw) / 2, y = top + h/2 - 115*u;
    const bool waiting = tab.role == Rol::Pidiendo;
    tarjetaVidrio(gr, RectF(x, y, cw, 230*u), 18*u, waiting ? kAmbar : kRojo, true);
    cajaIcono(gr, RectF(w/2 - 22*u, y + 19*u, 44*u, 44*u), IcoEquipo, waiting ? kAmbar : kRojo);
    texto(gr, tab.name, L"Segoe UI", FontStyleBold, 20*u, kTexto, RectF(x+12*u,y+70*u,cw-24*u,32*u),
          StringAlignmentCenter, true);
    texto(gr, waiting ? L"Esperando que el equipo acepte la solicitud…" : tab.reason, L"Segoe UI",
          FontStyleRegular, 14*u, kTenue, RectF(x+12*u,y+103*u,cw-24*u,48*u), StringAlignmentCenter);
    const REAL bw = std::min(184*u, (cw - 34*u)/2);
    reconnectBox = waiting ? RectF() : RectF(w/2 - bw - 5*u, y+164*u, bw, 41*u);
    closeTabBox = RectF(waiting ? (w-bw)/2 : w/2 + 5*u, y+164*u, bw, 41*u);
    if (!waiting) botonMarca(gr, reconnectBox, L"Reconectar", IcoFlecha, true, false, 13*u);
    botonMarca(gr, closeTabBox, waiting ? L"Cancelar" : L"Cerrar pestaña", IcoCruz, false, false, 13*u);
}

void arrangeTabs() {
    if (!g_principal) return;
    RECT r{};
    GetClientRect(g_principal, &r);
    if (!r.right || !r.bottom) return;
    const int top = stripHeight(r.right);
    firstTab = layoutTabs(static_cast<REAL>(r.right), tabScale(r.right), firstTab, activeTab).first;
    for (const auto& entry : views) {
        const HWND child = entry.second->g_visor;
        if (!child) continue;
        if (entry.first != activeTab) ShowWindow(child, SW_HIDE);
        else {
            SetWindowPos(child, HWND_TOP, 0, top, r.right, r.bottom - top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
        }
    }
    const int i = tabIndex(activeTab);
    const auto title = i < 0 ? std::wstring(L"Kairos Remote") : tabs[i].name + L" · Kairos Remote";
    SetWindowTextW(g_principal, title.c_str());
    if (activeTab && destinationPassword) ShowWindow(destinationPassword, SW_HIDE);
    InvalidateRect(g_principal, nullptr, FALSE);
}

void leaveFullscreen() {
    auto it = views.find(activeTab);
    if (pantallaCompleta && it != views.end()) it->second->alternarPantallaCompleta(it->second->g_visor);
}

void selectTab(uint32_t id) {
    if (id && tabIndex(id) < 0) return;
    if (id != activeTab) leaveFullscreen();
    activeTab = id;
    reconnectBox = closeTabBox = {};
    SetFocus(g_principal);
    arrangeTabs();
    routeClipboard(g_principal, activeTab);
}

bool openTab(uint32_t code, const char* password, size_t size) {
    const uint32_t id = pedir_sesion(code, password, size);
    if (!id) return false;
    if (tabIndex(id) < 0) {
        auto name = knownName(code);
        auto old = std::find_if(tabs.begin(), tabs.end(), [code](const SessionTab& t) {
            return t.code == code && t.role == Rol::Ninguno;
        });
        if (old != tabs.end() && name == formatear_codigo(code)) name = old->name;
        SessionTab next{id, code, name, {}, Rol::Pidiendo, {}};
        if (password && size) next.secret.assign(password, size);
        if (old == tabs.end()) tabs.push_back(next);
        else { wipeSecret(old->secret); *old = next; }
        wipeSecret(next.secret);
    }
    selectTab(id);
    return true;
}

void closeTab(uint32_t id) {
    int i = tabIndex(id);
    if (i < 0) return;
    if (tabs[i].role == Rol::Viendo && kairosAsk(g_principal, L"Cortar la conexión",
        L"¿Cortar la conexión con " + tabs[i].name + L"? Vas a dejar de ver y controlar ese equipo.",
        {L"Cancelar", L"Cortar la conexión"}, true) != 1) return;
    i = tabIndex(id);
    if (i < 0) return;
    if (id == activeTab) leaveFullscreen();
    terminar_sesion(id);
    wipeSecret(tabs[i].secret);
    tabs.erase(tabs.begin() + i);
    if (activeTab == id) selectTab(tabs.empty() ? 0 : tabs[std::min(i, static_cast<int>(tabs.size()) - 1)].id);
    else arrangeTabs();
}

bool tabShortcut(WPARAM key, bool ctrl, bool shift, bool viewerFocus) {
    if (viewerFocus || !ctrl) return false;
    if (key == 'W') { closeTab(activeTab); return true; }
    if (key != VK_TAB) return false;
    const int n = static_cast<int>(tabs.size()) + 1;
    const int next = (tabIndex(activeTab) + 1 + (shift ? n - 1 : 1)) % n;
    selectTab(next ? tabs[next - 1].id : 0);
    return true;
}

void tabClick(int width, REAL x, REAL y, bool middle) {
    const auto hit = hitTab(layoutTabs(static_cast<REAL>(width), tabScale(width), firstTab, 0), x, y);
    if (middle) { if (hit.id) closeTab(hit.id); return; }
    if (hit.action == TabAction::Close) closeTab(hit.id);
    else if (hit.action == TabAction::Select) selectTab(hit.id);
    else if (hit.action != TabAction::None) {
        firstTab += hit.action == TabAction::Previous ? -1 : 1;
        InvalidateRect(g_principal, nullptr, FALSE);
    } else if (activeTab && closeTabBox.Contains(x, y)) closeTab(activeTab);
    else if (activeTab && reconnectBox.Contains(x, y)) {
        const int i = tabIndex(activeTab);
        if (i >= 0 && tabs[i].role == Rol::Ninguno && !openTab(tabs[i].code, nullptr, 0)) {
            tabs[i].reason = L"El servicio de sesiones todavía no está disponible.";
            InvalidateRect(g_principal, nullptr, FALSE);
        }
    }
}

bool hasTechnicians() {
    return std::any_of(tabs.begin(), tabs.end(), [](const SessionTab& t) { return t.role != Rol::Ninguno; });
}

INT_PTR CALLBACK closeProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM) {
    if (msg == WM_INITDIALOG) {
        EnableWindow(GetDlgItem(hwnd, 232), enBandeja);
        return TRUE;
    }
    if (msg == WM_CLOSE || msg == WM_COMMAND) {
        const int choice = msg == WM_CLOSE ? IDCANCEL : LOWORD(wp);
        if (choice == 231 || choice == 232 || choice == IDCANCEL) {
            EndDialog(hwnd, choice);
            return TRUE;
        }
    }
    return FALSE;
}

void alCambiarSesion(HWND principal, WPARAM event, uint32_t id = 0) {
    if (event) {
        if (event == 2) { receiveClipboard(principal, id); return; }
        auto it = views.find(id);
        if (it == views.end()) return;
        auto ui = it->second;
        if (event >= 100) ui->desktopNotice(static_cast<uint32_t>(event - 100), id);
        else ui->event(event);
        return;
    }
    EstadoSesion ended;
    while (take_ended(ended)) {
        const auto key = ended.generation;
        auto it = views.find(key);
        if (key == activeTab) leaveFullscreen();
        if (it != views.end()) {
            it->second->closeWindows();
            views.erase(it);
        }
        const int i = tabIndex(key);
        if (i >= 0) {
            tabs[i].role = Rol::Ninguno;
            wipeSecret(tabs[i].secret);
            restorePrechat(tabs[i].code);
            tabs[i].reason = ended.aviso.empty() ? L"La sesión terminó." : ended.aviso;
        } else if (!ended.otro && !ended.aviso.empty()) feedback = ended.aviso;
    }
    std::vector<EstadoSesion> sharing, prompt;
    for (const auto& state : leer_sesiones()) {
        const uint32_t key = state.generation;
        if (state.rol == Rol::Preguntado && prompt.empty()) prompt.push_back(state);
        if (state.rol == Rol::Preparando || state.rol == Rol::Compartiendo) sharing.push_back(state);
        const int i = tabIndex(key);
        if (i >= 0) {
            tabs[i].role = state.rol;
            if (!state.quien.empty()) tabs[i].name = state.quien;
            // El equipo aceptó la contraseña: guardarla en el panel (requiere la sesión del panel en esta app).
            if (state.rol == Rol::Viendo && !tabs[i].secret.empty() &&
                requestDevices(DeviceAction::Save, tabs[i].code, tabs[i].secret.c_str()))
                wipeSecret(tabs[i].secret);
        }
        if (!active_session(state)) continue;
        auto& ui = views[key];
        if (!ui) {
            ui = std::make_shared<SessionUI>();
            ui->viewerGeneration = key;
            ui->peerLabel = i >= 0 ? tabs[i].name : state.quien;
            if (state.rol == Rol::Viendo) {
                if (i < 0 || !ui->createViewer(state)) terminar_sesion(key);
            }
            std::vector<ChatWindow::Line> history;
            if (chat_allowed(state) && takePrechatHistory(state.otro, state.rol == Rol::Compartiendo, history)) {
                ui->chat.lines = history;  // puede estar vacía si se pidió Conectar desde el chat sin mensajes
                ui->showChat(true);
                ui->chat.show(true);
            }
        }
    }
    localBar.update(sharing);
    requestNotice.update(std::move(prompt));
    for (const auto& state : sharing) if (state.rol == Rol::Preparando) {
        if (IsWindowVisible(localBar.g_aviso)) start_sharing(state.generation);
        else terminar_sesion(state.generation);
    }
    routeClipboard(principal, activeTab);
    arrangeTabs();
    promptNotes();
}
