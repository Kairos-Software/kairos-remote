// Mis equipos. El hilo de interfaz solo conserva el listado sin contraseñas.
constexpr UINT_PTR kRefreshDevices = 43, kDeviceNotice = 44, kPasteError = 45;
REAL deviceDpi = 0;

struct DeviceRow {
    size_t index;
    RectF box, copy, connect, password, link;  // link: «Vincular a mi cuenta» (entrada 044)
};
constexpr int kSlots = 5;  // por fila: copiar, contraseña, conectar, fila (doble clic) y vincular

struct DevicePage {
    std::wstring account, error, notice, query;
    bool active = false, loading = false, connecting = false, unlinked = false, linking = false;
    bool loaded = false, changing = false, polling = false;
    bool all = false, admin = false;  // entrada 045: un administrador puede pedir todos los equipos
    std::vector<kr_panel_device> list;
    std::vector<DeviceRow> rows;
    RectF login, prev, next, search, toggle, add, own, logout;  // logout: entrada 050
    uint32_t addCode = 0, verifyRemoval = 0;
    int first = 0, perPage = 1, matches = 0;
    uint32_t clickedCode = 0;
} devices;

std::wstring deviceText(const char* value) {
    wchar_t text[151]{};
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value, -1, text, 151);
    return text;
}

std::wstring elapsedText(int64_t seconds) {
    struct Unit { int seconds; const wchar_t* single; const wchar_t* plural; };
    static const Unit units[] = {{31536000, L"año", L"años"}, {2592000, L"mes", L"meses"},
        {86400, L"día", L"días"}, {3600, L"hora", L"horas"}, {60, L"minuto", L"minutos"}};
    for (auto unit : units) {
        if (seconds < unit.seconds) continue;
        const auto n = seconds / unit.seconds;
        return std::to_wstring(n) + L" " + (n == 1 ? unit.single : unit.plural);
    }
    return L"menos de un minuto";
}

std::wstring devicePresence(const kr_panel_device& device) {
    const auto seconds = device.online ? device.online_seconds : device.last_seen_seconds;
    if (seconds < 0) return device.online ? L"En línea" : L"Sin conexión";
    return (device.online ? L"En línea hace " : L"Última señal hace ") + elapsedText(seconds);
}

bool linkedToAccount(uint32_t code) {
    return std::any_of(devices.list.begin(), devices.list.end(), [code](const kr_panel_device& d) {
        return d.code == code && d.linked == 1;
    });
}

uint32_t typedCode(const std::wstring& query, uint32_t ownCode) {
    std::wstring digits;
    for (auto c : query) {
        if (c == L' ' || c == L'-' || c == L'.') continue;
        if (c < L'0' || c > L'9') return 0;
        digits += c;
    }
    if (digits.size() != 9 || digits[0] == L'0') return 0;
    const uint32_t code = static_cast<uint32_t>(std::stoul(digits));
    return code == ownCode || linkedToAccount(code) ? 0 : code;
}

bool matchesDevice(const kr_panel_device& d, const std::wstring& query) {
    if (query.empty()) return true;
    for (const char* value : {d.alias, d.name, d.client}) {
        const auto text = deviceText(value);
        if (FindNLSString(LOCALE_USER_DEFAULT, FIND_FROMSTART | NORM_IGNORECASE,
                text.c_str(), -1, query.c_str(), -1, nullptr) >= 0) return true;
    }
    std::wstring digits;
    for (auto c : query) if (c != L' ' && c != L'-' && c != L'.') digits += c;
    return !digits.empty() && std::to_wstring(d.code).find(digits) != std::wstring::npos;
}

void deviceNotice(HWND window, const std::wstring& text) {
    devices.notice = text;
    SetTimer(window, kDeviceNotice, 4500, nullptr);
    InvalidateRect(window, nullptr, FALSE);
}

const wchar_t* deviceError(const kr_device_reply& reply) {
    switch (reply.http_status) {
        case 200: return nullptr;
        case 401: return L"El panel no reconoce este equipo. Verificá el registro.";
        case 403: return !std::strcmp(reply.error, "sin_cuenta") ? L"Iniciá sesión para ver tus equipos." :
            L"Tu cuenta no tiene permiso para acceder a la contraseña.";
        case 404: return L"No hay un equipo activo con ese ID en tu cuenta.";
        case 409: return L"Ese equipo ya está en otra cuenta. Un administrador puede reasignarlo.";
        case 429: return L"Demasiadas consultas. Esperá unos minutos.";
        default: return L"No se pudo consultar el panel. Revisá la conexión.";
    }
}

void refreshDevices() {
    if (!devices.active || devices.account.empty() || devices.connecting || devices.changing || devices.loading || passwordDialog) return;
    devices.loading = requestDevices(devices.all ? DeviceAction::ListAll : DeviceAction::List);
    if (!devices.loading) {
        devices.error = L"No se pudo consultar la cuenta por una conexión segura.";
        InvalidateRect(g_principal, nullptr, FALSE);
    }
}

void leaveDevices(HWND window) {
    KillTimer(window, kRefreshDevices);
    KillTimer(window, kDeviceNotice);
    cancelDevices();
    if (passwordDialog) EndDialog(passwordDialog, IDCANCEL);
    devices = {};
}

bool showingDevices() {
    return settingsOpen ? selected == Account : page == 2;
}

void syncDevices(HWND window) {
    if (!showingDevices() || IsIconic(window) || !IsWindowVisible(window)) {
        if (devices.active) leaveDevices(window);
        return;
    }
    const auto view = leer_vista();
    if (!devices.active || devices.account != view.account) {
        leaveDevices(window);
        devices.active = true;
        devices.account = view.account;
        if (!view.accountBusy) refreshDevices();
    }
    const bool poll = !settingsOpen && !view.account.empty();
    if (poll != devices.polling) {
        if (poll) SetTimer(window, kRefreshDevices, 15000, nullptr);
        else KillTimer(window, kRefreshDevices);
        devices.polling = poll;
    }
    if (devices.linking && !view.accountBusy) refreshDevices();
    devices.linking = view.accountBusy;
}

// Los segundos pueden variar sin cambiar el texto visible («hace 2 minutos»).
bool sameDevice(const kr_panel_device& a, const kr_panel_device& b) {
    return a.code == b.code && a.linked == b.linked && a.has_password == b.has_password &&
           a.online == b.online && a.battery == b.battery && a.charging == b.charging &&
           !std::strcmp(a.name, b.name) && !std::strcmp(a.alias, b.alias) && !std::strcmp(a.client, b.client) &&
           !std::strcmp(a.account, b.account) && !std::strcmp(a.system, b.system) &&
           !std::strcmp(a.system_version, b.system_version) && !std::strcmp(a.kairos_version, b.kairos_version) &&
           devicePresence(a) == devicePresence(b);
}

bool acceptList(DeviceResult& result) {
    const auto& reply = result.reply;
    const auto error = deviceError(reply);
    devices.loading = false;
    const bool admin = reply.admin == 1;
    const bool unlinked = reply.http_status == 403 && !std::strcmp(reply.error, "sin_cuenta");
    if (devices.loaded && !error && devices.error.empty() && devices.admin == admin &&
        devices.list.size() == result.devices.size() &&
        std::equal(devices.list.begin(), devices.list.end(), result.devices.begin(), sameDevice)) return false;
    devices.loaded = !error;
    devices.admin = admin;
    if (!admin) devices.all = false;
    devices.unlinked = unlinked;
    devices.error = error ? error : L"";
    devices.rows.clear();
    devices.own = devices.add = {};
    devices.list.clear();
    if (!error) devices.list = std::move(result.devices);
    return true;
}

void changeMembership(HWND window, uint32_t code, bool add) {
    if (devices.changing || devices.connecting || !devices.active || !devices.loaded ||
        code < 100000000 || code > 999999999 || devices.account.empty()) return;
    const auto view = leer_vista();
    if (view.accountBusy || view.account != devices.account || (!add && code != view.codigo)) return;
    if (requestDevices(add ? DeviceAction::Link : DeviceAction::Unlink, code)) {
        devices.loading = false;  // el trabajador reemplaza la consulta anterior
        devices.changing = true;
        deviceNotice(window, add ? L"Agregando a tu cuenta…" : L"Quitando de tu cuenta…");
    } else deviceNotice(window, L"No se pudo consultar el panel.");
}

void changeOwnDevice(HWND window) {
    const auto view = leer_vista();
    if (view.account != devices.account || view.accountBusy || !devices.own.Width) return;
    changeMembership(window, view.codigo, !linkedToAccount(view.codigo));
}

void startDeviceSession(HWND window, uint32_t code, const char* password) {
    if (code == leer_vista().codigo) deviceNotice(window, L"Es el ID de este equipo.");
    else if (leer_sesion().rol != Rol::Ninguno) deviceNotice(window, L"Ya hay una sesión en curso.");
    else if (!pedir_sesion(code, password, password ? std::strlen(password) : 0))
        deviceNotice(window, L"No se pudo conectar. Verificá el servicio de sesiones.");
    else {
        // Inicio tiene el botón para cancelar y muestra los avisos del relay.
        leaveDevices(window);
        page = 0;
        target = std::to_wstring(code);
        SetWindowTextW(destinationPassword, L"");
        SendMessageW(destinationPassword, EM_EMPTYUNDOBUFFER, 0, 0);
        feedback = L"Esperando la respuesta de " + formatear_codigo(code) + L"…";
    }
}

bool deviceUpdate(HWND window) {
    const bool active = devices.active;
    syncDevices(window);
    auto result = takeDeviceResult();
    if (!devices.active || !result) {
        const auto v = leer_vista();
        return active != devices.active || v.estado != paintedView.estado || v.codigo != paintedView.codigo ||
               v.http_status != paintedView.http_status || v.account != paintedView.account ||
               v.name != paintedView.name || v.accountBusy != paintedView.accountBusy ||
               v.accountMessage != paintedView.accountMessage || v.updateBusy != paintedView.updateBusy ||
               v.updateMessage != paintedView.updateMessage;
    }
    const auto& reply = result->reply;
    const wchar_t* error = deviceError(reply);
    if (result->action == DeviceAction::List || result->action == DeviceAction::ListAll) {
        const bool redraw = acceptList(*result);
        if (devices.verifyRemoval) {
            deviceNotice(window, devices.loaded && !linkedToAccount(devices.verifyRemoval) ?
                         L"Equipo quitado de tu cuenta." : L"No se pudo confirmar la baja del equipo.");
            devices.verifyRemoval = 0;
        }
        return redraw;
    } else if (result->action == DeviceAction::Unlink) {
        devices.changing = false;
        devices.loaded = false;
        deviceNotice(window, !error ? L"Equipo quitado de tu cuenta." :
                     reply.http_status == 403 && !std::strcmp(reply.error, "sin_permiso") ?
                     L"Tu cuenta no tiene permiso para quitar equipos." : error);
        refreshDevices();
    } else if (result->action == DeviceAction::Link) {
        devices.changing = false;
        if (!error) {
            deviceNotice(window, L"Equipo agregado a tu cuenta.");
            devices.loaded = false;
            devices.query.clear();
            devices.first = 0;
        } else deviceNotice(window, reply.http_status == 403 && !std::strcmp(reply.error, "sin_permiso") ?
                                      L"Tu cuenta no tiene permiso para agregar equipos." : error);
        refreshDevices();
    } else if (result->action == DeviceAction::Connect) {
        devices.connecting = false;
        if (reply.http_status == 404 || !std::strcmp(reply.error, "sin_cuenta")) deviceNotice(window, error);
        else startDeviceSession(window, result->code, error ? nullptr : reply.password);
    } else finishPasswordRequest(*result, error);
    return true;
}

void openDevicePassword(HWND window, uint32_t code) {
    DialogState state{DialogMode::Access, code};
    state.remote = state.enabled = true;
    const auto outcome = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(100), window,
                                        dialogProc, reinterpret_cast<LPARAM>(&state));
    if (state.font) DeleteObject(state.font);
    if (outcome == IDOK) deviceNotice(window, L"Contraseña actualizada en el panel.");
    if (outcome == -1) deviceNotice(window, L"No se pudo abrir el cuadro de contraseña.");
    refreshDevices();
}

void scrollDevices(HWND window, int delta) {
    const int last = (std::max(1, devices.matches) - 1) / devices.perPage * devices.perPage;
    devices.first = std::clamp(devices.first + delta * devices.perPage, 0, last);
    devices.rows.clear();
    InvalidateRect(window, nullptr, FALSE);
}

int deviceHit(REAL x, REAL y) {
    if (devices.login.Contains(x, y)) return 10;
    if (devices.prev.Contains(x, y)) return 11;
    if (devices.next.Contains(x, y)) return 12;
    if (devices.search.Contains(x, y)) return 13;
    if (devices.toggle.Contains(x, y)) return 14;
    if (devices.add.Contains(x, y)) return 15;
    if (devices.own.Contains(x, y)) return 16;
    if (devices.logout.Contains(x, y)) return 17;
    for (const auto& row : devices.rows) {
        const int id = 20 + static_cast<int>(row.index) * kSlots;
        if (row.link.Contains(x, y)) return id + 4;
        if (row.copy.Contains(x, y)) return id;
        if (row.password.Contains(x, y)) return id + 1;
        if (row.connect.Contains(x, y)) return id + 2;
        if (row.box.Contains(x, y)) return id + 3;
    }
    return 0;
}

void clickDevice(HWND window, REAL x, REAL y, bool twice) {
    const int hit = deviceHit(x, y);
    if (devices.connecting || devices.changing || passwordDialog || !devices.active) return;
    if (hit == 10 && !twice && !leer_vista().accountBusy) {
        if (showDialog(DialogMode::Account)) devices.linking = true;
    } else if (hit == 11 || hit == 12) scrollDevices(window, hit == 11 ? -1 : 1);
    else if (hit == 13 && twice) devices.query.clear();
    else if (hit == 14 && !twice) {
        devices.all = !devices.all;
        devices.first = 0;
        if (devices.loading) {
            cancelDevices();
            devices.loading = false;
        }
        refreshDevices();
    } else if (hit == 15 && !twice && devices.addCode) changeMembership(window, devices.addCode, true);
    else if (hit == 16 && !twice) changeOwnDevice(window);
    else if (hit == 17 && !twice && !leer_vista().accountBusy) {
        if (leer_vista().estado != Estado::EnLinea || !g_config.url.https)
            deviceNotice(window, L"Se necesita una conexión segura con el panel.");
        else if (!change_account(nullptr, nullptr)) deviceNotice(window, L"No se pudo cerrar la sesión.");
    }
    else if (hit >= 20) {
        const auto& d = devices.list[static_cast<size_t>((hit - 20) / kSlots)];
        const int action = (hit - 20) % kSlots;
        const uint32_t code = d.code;
        // Si el refresco reordenó las filas entre ambos clics no abrir otro ID.
        if (twice && (action != 3 || devices.clickedCode != code)) return;
        devices.clickedCode = action == 3 ? code : 0;
        if (action == 4) {
            if (d.linked == 0) changeMembership(window, code, true);
        } else if (action == 0) deviceNotice(window, copyCode(window, code) ? L"ID copiado" : L"No se pudo copiar el ID.");
        else if (action == 1) {
            if (devices.loading) {
                cancelDevices();
                devices.loading = false;
            }
            openDevicePassword(window, code);
        } else if (action == 2 || twice) {
            if (code == leer_vista().codigo) deviceNotice(window, L"Es el ID de este equipo.");
            else if (d.has_password && requestDevices(DeviceAction::Connect, code)) {
                devices.loading = false;
                devices.connecting = true;
                deviceNotice(window, L"Consultando la contraseña…");
            } else startDeviceSession(window, code, nullptr);
        }
    }
    InvalidateRect(window, nullptr, FALSE);
}

RectF paintOwnDevice(Graphics& g, RectF box, REAL u, const Vista& view, bool settings) {
    const bool known = devices.account == view.account && devices.loaded && view.codigo >= 100000000 && view.codigo <= 999999999;
    const bool linked = known && linkedToAccount(view.codigo);
    const bool stacked = box.Width < 565 * u;
    const REAL pad = 14 * u;
    const REAL bw = std::min(box.Width - 2 * pad, (linked ? settings ? 204 : 124 : 302) * u);
    const REAL bh = std::min(40 * u, box.Height * (stacked ? .37f : .65f));
    const REAL left = box.X + pad;
    const REAL width = box.Width - 2 * pad - (stacked ? 0 : bw + pad);
    const REAL textHeight = stacked ? box.Height - bh - 10 * u : box.Height;
    const RectF button(stacked ? box.X + (box.Width - bw) / 2 : box.GetRight() - pad - bw,
                       stacked ? box.GetBottom() - bh - 8 * u : box.Y + (box.Height - bh) / 2, bw, bh);
    const bool hot = settings ? focused == 1 : hover == 16;
    tarjetaVidrio(g, box, 14 * u, linked ? kVerde : accent(), settings && hot);
    auto name = localName();
    if (name.empty()) name = L"Este equipo";
    const auto align = stacked ? StringAlignmentCenter : StringAlignmentNear;
    const REAL idWidth = std::min(width * .48f, 122 * u);
    const REAL nameWidth = stacked ? width - idWidth - 5 * u :
        std::min(width - idWidth - 5 * u, measureText(g, name, L"Segoe UI", FontStyleBold, 15 * u).Width + 16 * u);
    const REAL font = std::min(15 * u, textHeight * .31f);
    texto(g, name, L"Segoe UI", FontStyleBold, font, kTexto,
          RectF(left, box.Y + textHeight * .08f, nameWidth, textHeight * .44f), align, true);
    texto(g, formatear_codigo(view.codigo), L"Segoe UI", FontStyleBold, font, accent(),
          RectF(left + nameWidth + 5 * u, box.Y + textHeight * .08f, idWidth, textHeight * .44f), align, true);
    const wchar_t* status = !known ? (devices.error.empty() ? L"Consultando este equipo…" : L"Estado no disponible") :
        linked ? L"Este equipo está en tu cuenta" : L"Este equipo no está en tu cuenta";
    texto(g, status, L"Segoe UI", FontStyleRegular, std::min(font, ajustar(g, status, L"Segoe UI", FontStyleRegular,
          14 * u, width)), linked ? kVerde : kTenue,
          RectF(left, box.Y + textHeight * .48f, width, textHeight * .43f), align, true);
    devices.own = {};
    if (known) {
        const bool busy = devices.changing || view.accountBusy;
        if (!busy) devices.own = button;
        botonMarca(g, button, linked ? settings ? L"Quitar de mi cuenta" : L"Quitar" : L"Agregar este equipo a mi cuenta",
                   linked ? IcoCruz : IcoFlecha, !linked, hot, std::min({15 * u, bh * .43f, bw / (linked ? settings ? 13.f : 8.f : 19.f)}), busy);
    }
    return devices.own;
}

std::wstring accountNotice(const Vista& v) {
    if (!devices.notice.empty()) return devices.notice;
    if (!devices.error.empty()) return devices.error;
    if (!settingsMessage.empty()) return settingsMessage;
    return v.accountMessage == L"Cuenta vinculada." ? L"Sesión iniciada." : v.accountMessage;
}

void paintDevices(Graphics& g, RectF area, REAL scale, const Vista& view, HDC dc) {
    const REAL x = area.X, w = area.Width;
    const REAL dpi = deviceDpi > 0 ? deviceDpi : escalaDe(g_principal);
    const REAL u = std::max(.62f, std::min({w / 300, area.Height / 410, 2.8f,
                                           std::max({.82f, scale, .82f * dpi})}));
    const bool narrow = w < 640 * u;
    auto label = [&](RectF box, const std::wstring& value, REAL size, uint32_t color,
                     bool bold = false, StringAlignment align = StringAlignmentNear) {
        texto(g, value, L"Segoe UI", bold ? FontStyleBold : FontStyleRegular, size * u, color, box, align, true);
    };
    devices.login = devices.prev = devices.next = devices.search = devices.toggle = devices.add = devices.own = devices.logout = RectF();
    devices.addCode = 0;
    devices.rows.clear();
    const bool login = view.account.empty() || devices.unlinked;
    if (login) {
        const REAL mid = area.Y + area.Height * .46f;
        tarjetaVidrio(g, area, 18 * u, accent());
        cajaIcono(g, RectF(x + w / 2 - 26 * u, mid - 92 * u, 52 * u, 52 * u), IcoEquipo, accent());
        label(RectF(x, mid - 30 * u, w, 34 * u), L"Mis equipos", 20, kTexto, true, StringAlignmentCenter);
        const std::wstring info = !view.accountMessage.empty() && view.account.empty() ?
            view.accountMessage : L"Iniciá sesión para ver los equipos de tu cuenta.";
        texto(g, info, L"Segoe UI", FontStyleRegular, 15 * u, kTenue,
              RectF(x + 10, mid + 6 * u, w - 20, 48 * u), StringAlignmentCenter);
        if (!view.accountBusy) {
            devices.login = RectF(x + w / 2 - 98 * u, mid + 66 * u, 196 * u, 44 * u);
            botonMarca(g, devices.login, L"Iniciar sesión", IcoFlecha, true, hover == 10, 15 * u);
        }
        return;
    }

    const REAL ownHeight = (w < 565 * u ? 102 : 70) * u;
    paintOwnDevice(g, RectF(x, area.Y, w, ownHeight), u, view, false);
    area.Y += ownHeight + 10 * u;
    area.Height -= ownHeight + 10 * u;
    std::vector<size_t> filtered;
    for (size_t i = 0; i < devices.list.size(); ++i)
        if (matchesDevice(devices.list[i], devices.query)) filtered.push_back(i);
    devices.matches = static_cast<int>(filtered.size());
    const REAL bar = narrow ? 72 * u : 48 * u;
    const REAL rowHeight = (narrow ? 180 : w < 1040 * u ? 125 : 104) * u;
    const REAL available = area.Height - bar - 42 * u;
    devices.perPage = std::max(1, static_cast<int>(available / rowHeight));
    const int last = (std::max(1, devices.matches) - 1) / devices.perPage;
    devices.first = std::min(last, devices.first / devices.perPage) * devices.perPage;
    devices.addCode = devices.loaded ? typedCode(devices.query, view.codigo) : 0;
    const REAL toolsWidth = narrow ? w : std::min(352 * u, w * .45f);
    const REAL searchWidth = toolsWidth - (devices.addCode ? 108 * u : 0);
    devices.search = RectF(area.GetRight() - toolsWidth, area.Y, searchWidth, 36 * u);
    if (devices.addCode) {
        devices.add = RectF(devices.search.GetRight() + 8 * u, area.Y, 100 * u, 36 * u);
        botonMarca(g, devices.add, L"Agregar", IcoFlecha, true, hover == 15, 14 * u, devices.changing);
    }
    fieldSurface(g, devices.search, !devices.query.empty());
    label(RectF(devices.search.X + 12 * u, area.Y, searchWidth - 24 * u, 36 * u),
          devices.query.empty() ? L"Buscá, o escribí un ID para agregarlo" : devices.query + L"|",
          14, devices.query.empty() ? kTenue : kTexto);
    REAL headerWidth = narrow ? w : w - toolsWidth - 10 * u;
    if (devices.admin) {
        // Entrada 045: solo un administrador ve los equipos de todos, y solo si lo pide.
        const REAL tw = 150 * u;
        devices.toggle = narrow ? RectF(area.GetRight() - tw, area.Y + 38 * u, tw, 32 * u) :
                                  RectF(devices.search.X - tw - 10 * u, area.Y + 2 * u, tw, 32 * u);
        botonMarca(g, devices.toggle, devices.all ? L"Solo los míos" : L"Ver todos", IcoEquipo, false,
                   hover == 14, 13 * u);
        headerWidth -= tw + 10 * u;
    }
    if (!view.accountBusy) {
        // Entrada 050: cerrar la sesión de la cuenta también desde Mis equipos (antes solo en Ajustes → Cuenta).
        const REAL lw = 150 * u, used = devices.toggle.Width ? devices.toggle.Width + 10 * u : 0;
        devices.logout = narrow ? RectF(area.GetRight() - used - lw, area.Y + 38 * u, lw, 32 * u) :
                                  RectF(devices.search.X - used - lw - 10 * u, area.Y + 2 * u, lw, 32 * u);
        botonMarca(g, devices.logout, L"Cerrar sesión", IcoBack, false, hover == 17, 13 * u);
        if (!narrow) headerWidth -= lw + 10 * u;
    }
    label(RectF(x, area.Y + (narrow ? 36 * u : 0), narrow ? w - devices.logout.Width - devices.toggle.Width - 20 * u : headerWidth, 36 * u),
          devices.notice.empty() ? view.account + (devices.all ? L"   ·   todos   ·   " : L"   ·   ") +
              std::to_wstring(filtered.size()) + (filtered.size() == 1 ? L" equipo" : L" equipos") : devices.notice,
          15, devices.notice.empty() ? kTenue : accent(), true);

    const int end = std::min(devices.first + devices.perPage, devices.matches);
    if (!devices.matches) {
        const std::wstring info = !devices.error.empty() ? devices.error : !devices.loaded ? L"Cargando equipos…" :
            devices.list.empty() ? L"Todavía no agregaste equipos a tu cuenta. Agregá este equipo o escribí el ID de otro arriba." :
            devices.addCode ? L"Usá Agregar para sumar este ID a tu cuenta." :
            L"No hay coincidencias. Escribí un ID completo para agregarlo.";
        const REAL tw = std::min(w - 16 * u, 500 * u);
        texto(g, info, L"Segoe UI", FontStyleRegular, 16 * u, kTenue,
              RectF(x + (w - tw) / 2, area.Y + bar, tw, available), StringAlignmentCenter);
    }
    const REAL stride = std::min(rowHeight * 1.15f, available / devices.perPage);
    for (int i = devices.first; i < end; ++i) {
        const auto index = filtered[static_cast<size_t>(i)];
        const auto& d = devices.list[index];
        const REAL y = area.Y + bar + (i - devices.first) * stride;
        const REAL height = stride - 10 * u;
        const int id = 20 + static_cast<int>(index) * kSlots;
        DeviceRow row{};
        row.index = index;
        row.box = RectF(x, y, w, height);
        const uint32_t color = d.online ? kVerde : 0x92a4bb;

        const bool wide = w >= 1040 * u;
        const REAL left = x + 16 * u, right = x + w - 16 * u;
        const REAL inner = right - left;
        const REAL actionWidth = wide ? 366 * u : narrow ? inner : 360 * u;
        const REAL actionX = right - actionWidth;
        const REAL actionY = wide ? y + height / 2 - 19 * u : y + height - 49 * u;
        const REAL gap = 7 * u, buttons = actionWidth - gap * 2;
        row.copy = RectF(actionX, actionY, buttons * .29f, 37 * u);
        row.password = RectF(row.copy.GetRight() + gap, actionY, buttons * .38f, 37 * u);
        row.connect = RectF(row.password.GetRight() + gap, actionY, buttons * .33f, 37 * u);
        const REAL info = wide ? actionX - left - 12 * u : inner;
        const REAL col = narrow ? inner : info * .32f;
        const REAL top = wide ? y + height / 2 - 29 * u : y + 7 * u;
        const RectF chip(left + 135 * u, top + 30 * u, std::min(104 * u, col - 140 * u), 22 * u);
        if (d.linked == 0 && col > 230 * u) row.link = chip;
        devices.rows.push_back(row);
        if (!needsPaint(dc, row.box)) continue;
        const bool hot = hover >= id && hover < id + kSlots;
        cachedPiece(g, 20 + i - devices.first, row.box, color, [&](Graphics& layer) {
            tarjetaVidrio(layer, row.box, 14 * u, color);
        });
        if (hot) {
            GraphicsPath path;
            redondeado(path, x, y, w, height, 14 * u);
            Pen border(rgb(color, 120), 1.f);
            g.DrawPath(&border, &path);
        }
        const REAL font = std::min(14 * u, buttons / 24);
        botonMarca(g, row.copy, L"Copiar ID", IcoCopiar, false, hover == id, font);
        botonMarca(g, row.password, L"Contraseña", IcoCandado, false, hover == id + 1, font);
        botonMarca(g, row.connect, L"Conectar", IcoFlecha, true, hover == id + 2, font);

        SolidBrush dot(rgb(color));
        g.FillEllipse(&dot, left, top + 10 * u, 10 * u, 10 * u);
        label(RectF(left + 19 * u, top, col - 24 * u, 29 * u),
              deviceText(*d.alias ? d.alias : *d.name ? d.name : "Equipo"), 17, kTexto, true);
        label(RectF(left + 19 * u, top + 29 * u, col - 22 * u, 24 * u),
              formatear_codigo(d.code), 16, accent(), true);
        // Entrada 044: «Vinculado» si es de tu cuenta; si no, botón para vincularlo.
        if (d.linked >= 0 && col > 230 * u) {
            if (d.linked == 1) {
                GraphicsPath path;
                redondeado(path, chip.X, chip.Y, chip.Width, chip.Height, 11 * u);
                SolidBrush fill(rgb(kVerde, 28));
                g.FillPath(&fill, &path);
                label(chip, L"Vinculado", 12, kVerde, true, StringAlignmentCenter);
            } else {
                botonMarca(g, chip, L"Vincular", IcoFlecha, false, hover == id + 4, 12 * u);
            }
        }
        const REAL clientX = narrow ? left : left + col;
        const REAL clientY = narrow ? top + 54 * u : top;
        const REAL clientW = narrow ? inner * .5f : info * .30f;
        label(RectF(clientX, clientY, clientW - 6 * u, 29 * u),
              *d.client ? deviceText(d.client) : L"Sin cliente", 15, kTexto, true);
        auto system = deviceText(d.system);
        if (system == L"windows") system = L"Windows";
        if (system == L"android") system = L"Android";
        const auto version = deviceText(d.system_version);
        if (version.find(system) == 0) system = version;
        else if (!version.empty()) system += L" " + version;
        // Entrada 045: en la vista de todos, a qué usuario está asignado en lugar del sistema.
        if (devices.all) system = *d.account ? L"Usuario: " + deviceText(d.account) : L"Sin usuario";
        label(RectF(clientX, clientY + 29 * u, clientW - 6 * u, 24 * u), system, 14, devices.all ? kTexto : kTenue);
        const REAL statusX = clientX + clientW;
        const REAL statusW = left + info - statusX;
        label(RectF(statusX, clientY, statusW, 29 * u), devicePresence(d), 14, color, true);
        std::wstring battery;
        if (d.battery >= 0) battery = std::to_wstring(d.battery) + L" %";
        if (d.charging == 1) battery += battery.empty() ? L"Con cargador" : L" · Con cargador";
        else if (d.charging == 0) battery += battery.empty() ? L"Sin cargador" : L" · Sin cargador";
        if (battery.empty()) battery = L"Kairos " + deviceText(d.kairos_version);
        label(RectF(statusX, clientY + 29 * u, statusW, 24 * u), battery, 14, kTenue);
    }
    if (last > 0) {
        const REAL foot = area.GetBottom() - 38 * u;
        const REAL center = x + w / 2;
        label(RectF(center - 68 * u, foot, 136 * u, 36 * u), std::to_wstring(devices.first / devices.perPage + 1)
              + L" de " + std::to_wstring(last + 1), 14, kTexto, true, StringAlignmentCenter);
        if (devices.first > 0) {
            devices.prev = RectF(center - 114 * u, foot, 46 * u, 36 * u);
            botonMarca(g, devices.prev, L"", IcoBack, false, hover == 11, 15 * u);
        }
        if (end < devices.matches) {
            devices.next = RectF(center + 68 * u, foot, 46 * u, 36 * u);
            botonMarca(g, devices.next, L"", IcoFlecha, false, hover == 12, 15 * u);
        }
    }
}
