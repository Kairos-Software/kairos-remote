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
    bool all = false, admin = false;  // entrada 045: un administrador puede pedir todos los equipos
    std::vector<kr_panel_device> list;
    std::vector<DeviceRow> rows;
    RectF login, prev, next, search, toggle, add;
    uint32_t addCode = 0;             // ID escrito en la búsqueda que no está en la lista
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

// Entrada 045: un ID completo en la búsqueda (con o sin espacios) que no está en la lista se ofrece
// para agregarlo a la cuenta.
uint32_t typedCode(const std::wstring& query) {
    std::wstring digits;
    for (auto c : query) {
        if (c == L' ' || c == L'-' || c == L'.') continue;
        if (c < L'0' || c > L'9') return 0;
        digits += c;
    }
    if (digits.size() != 9 || digits[0] == L'0') return 0;
    const uint32_t code = static_cast<uint32_t>(std::stoul(digits));
    for (const auto& d : devices.list)
        if (d.code == code) return 0;
    return code;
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
    if (!devices.active || devices.account.empty() || devices.connecting || devices.loading || passwordDialog) return;
    devices.loading = requestDevices(devices.all ? DeviceAction::ListAll : DeviceAction::List);
    if (!devices.loading) devices.error = L"No se pudo consultar la cuenta por una conexión segura.";
}

void leaveDevices(HWND window) {
    KillTimer(window, kRefreshDevices);
    KillTimer(window, kDeviceNotice);
    cancelDevices();
    if (passwordDialog) EndDialog(passwordDialog, IDCANCEL);
    devices = {};
}

void syncDevices(HWND window) {
    if (page != 2 || settingsOpen || IsIconic(window) || !IsWindowVisible(window)) {
        if (devices.active) leaveDevices(window);
        return;
    }
    const auto view = leer_vista();
    if (!devices.active || devices.account != view.account) {
        leaveDevices(window);
        devices.active = true;
        devices.account = view.account;
        SetTimer(window, kRefreshDevices, 15000, nullptr);
        refreshDevices();
    }
    if (devices.linking && !view.accountBusy) refreshDevices();
    devices.linking = view.accountBusy;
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

void deviceUpdate(HWND window) {
    syncDevices(window);
    auto result = takeDeviceResult();
    if (!devices.active || !result) return;
    const auto& reply = result->reply;
    const wchar_t* error = deviceError(reply);
    if (result->action == DeviceAction::List || result->action == DeviceAction::ListAll) {
        devices.loading = false;
        devices.admin = reply.admin == 1;
        if (!devices.admin) devices.all = false;
        devices.unlinked = reply.http_status == 403 && !std::strcmp(reply.error, "sin_cuenta");
        devices.error = error ? error : L"";
        devices.rows.clear();
        devices.list.clear();
        if (!error) devices.list = std::move(result->devices);
    } else if (result->action == DeviceAction::Link) {
        if (!error) {
            deviceNotice(window, L"Equipo agregado a tu cuenta.");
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
    if (devices.connecting || passwordDialog || !devices.active) return;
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
    } else if (hit == 15 && !twice && devices.addCode) {
        if (devices.loading) {
            cancelDevices();
            devices.loading = false;
        }
        if (requestDevices(DeviceAction::Link, devices.addCode)) deviceNotice(window, L"Agregando a tu cuenta…");
        else deviceNotice(window, L"No se pudo consultar el panel.");
    }
    else if (hit >= 20) {
        const auto& d = devices.list[static_cast<size_t>((hit - 20) / kSlots)];
        const int action = (hit - 20) % kSlots;
        const uint32_t code = d.code;
        // Si el refresco reordenó las filas entre ambos clics no abrir otro ID.
        if (twice && (action != 3 || devices.clickedCode != code)) return;
        devices.clickedCode = action == 3 ? code : 0;
        if (action == 4) {
            if (d.linked == 0) {
                if (devices.loading) {
                    cancelDevices();
                    devices.loading = false;
                }
                if (requestDevices(DeviceAction::Link, code)) deviceNotice(window, L"Vinculando a tu cuenta…");
                else deviceNotice(window, L"No se pudo consultar el panel.");
            }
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

void paintDevices(Graphics& g, RectF area, REAL scale, const Vista& view) {
    const REAL x = area.X, w = area.Width;
    const REAL dpi = deviceDpi > 0 ? deviceDpi : escalaDe(g_principal);
    const REAL u = std::max(.72f, std::min({w / 300, area.Height / 294, 2.8f,
                                           std::max({.82f, scale, .82f * dpi})}));
    const bool narrow = w < 640 * u;
    auto label = [&](RectF box, const std::wstring& value, REAL size, uint32_t color,
                     bool bold = false, StringAlignment align = StringAlignmentNear) {
        Font font(L"Segoe UI", size * u, bold ? FontStyleBold : FontStyleRegular, UnitPixel);
        StringFormat format;
        format.SetAlignment(align);
        format.SetLineAlignment(StringAlignmentCenter);
        format.SetFormatFlags(StringFormatFlagsNoWrap);
        format.SetTrimming(StringTrimmingEllipsisCharacter);
        SolidBrush brush(rgb(color));
        g.DrawString(value.c_str(), -1, &font, box, &format, &brush);
    };
    devices.login = devices.prev = devices.next = devices.search = devices.toggle = devices.add = RectF();
    devices.addCode = 0;
    devices.rows.clear();
    const bool login = view.account.empty() || devices.unlinked;
    if (login || devices.list.empty()) {
        const REAL mid = area.Y + area.Height * .46f;
        tarjetaVidrio(g, area, 18 * u, accent());
        cajaIcono(g, RectF(x + w / 2 - 26 * u, mid - 92 * u, 52 * u, 52 * u), IcoEquipo, accent());
        const std::wstring title = login ? L"Vinculá tu cuenta" : !devices.error.empty() ?
            L"No se pudo cargar la lista" : devices.loading ? L"Cargando equipos…" : L"Todavía no hay equipos";
        label(RectF(x, mid - 30 * u, w, 34 * u), title, 20, kTexto, true, StringAlignmentCenter);
        const std::wstring info = login ? (!view.accountMessage.empty() && view.account.empty() ?
            view.accountMessage : L"Iniciá sesión para ver los equipos asociados a tu cuenta.") :
            !devices.error.empty() ? devices.error : devices.loading ? L"Consultando al panel." :
            L"Los equipos que vincules aparecerán acá.";
        texto(g, info, L"Segoe UI", FontStyleRegular, 15 * u, kTenue,
              RectF(x + 10, mid + 6 * u, w - 20, 48 * u), StringAlignmentCenter);
        if (login && !view.accountBusy) {
            devices.login = RectF(x + w / 2 - 98 * u, mid + 66 * u, 196 * u, 44 * u);
            botonMarca(g, devices.login, L"Iniciar sesión", IcoFlecha, true, hover == 10, 15 * u);
        }
        return;
    }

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
    const REAL searchWidth = narrow ? w : std::min(330 * u, w * .38f);
    devices.search = RectF(area.GetRight() - searchWidth, area.Y, searchWidth, 36 * u);
    fieldSurface(g, devices.search, !devices.query.empty());
    label(RectF(devices.search.X + 12 * u, area.Y, searchWidth - 24 * u, 36 * u),
          devices.query.empty() ? L"Buscá, o escribí un ID para agregarlo" : devices.query + L"|",
          14, devices.query.empty() ? kTenue : kTexto);
    REAL headerWidth = narrow ? w : w - searchWidth - 10 * u;
    if (devices.admin) {
        // Entrada 045: solo un administrador ve los equipos de todos, y solo si lo pide.
        const REAL tw = 150 * u;
        devices.toggle = narrow ? RectF(area.GetRight() - tw, area.Y + 38 * u, tw, 32 * u) :
                                  RectF(devices.search.X - tw - 10 * u, area.Y + 2 * u, tw, 32 * u);
        botonMarca(g, devices.toggle, devices.all ? L"Solo los míos" : L"Ver todos", IcoEquipo, false,
                   hover == 14, 13 * u);
        if (!narrow) headerWidth -= tw + 10 * u;
    }
    label(RectF(x, area.Y + (narrow ? 36 * u : 0), headerWidth, 36 * u),
          devices.notice.empty() ? view.account + (devices.all ? L"   ·   todos   ·   " : L"   ·   ") +
              std::to_wstring(filtered.size()) + (filtered.size() == 1 ? L" equipo" : L" equipos") : devices.notice,
          15, devices.notice.empty() ? kTenue : accent(), true);

    const int end = std::min(devices.first + devices.perPage, devices.matches);
    devices.addCode = typedCode(devices.query);
    if (devices.addCode) {
        // Agregar por ID: el panel lo vincula si no es de otra cuenta y la cuenta puede modificar equipos.
        const REAL bw = std::min(w, 420 * u);
        devices.add = RectF(x + (w - bw) / 2, area.Y + bar + 18 * u, bw, 46 * u);
        botonMarca(g, devices.add, L"Agregar " + formatear_codigo(devices.addCode) + L" a mi cuenta", IcoFlecha, true,
                   hover == 15, 15 * u);
        label(RectF(x, devices.add.GetBottom() + 6 * u, w, 30 * u),
              L"Lo vas a ver en esta lista y en el panel con tu usuario.", 13, kTenue, false, StringAlignmentCenter);
    } else if (!devices.matches)
        label(RectF(x, area.Y + bar, w, available), L"No hay coincidencias. Escribí un ID completo para agregarlo.",
              16, kTenue, false, StringAlignmentCenter);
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
        tarjetaVidrio(g, row.box, 14 * u, color, hover >= id && hover < id + kSlots);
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
        const REAL font = std::min(14 * u, buttons / 24);
        botonMarca(g, row.copy, L"Copiar ID", IcoCopiar, false, hover == id, font);
        botonMarca(g, row.password, L"Contraseña", IcoCandado, false, hover == id + 1, font);
        botonMarca(g, row.connect, L"Conectar", IcoFlecha, true, hover == id + 2, font);

        const REAL top = wide ? y + height / 2 - 29 * u : y + 7 * u;
        const REAL info = wide ? actionX - left - 12 * u : inner;
        const REAL col = narrow ? inner : info * .32f;
        SolidBrush dot(rgb(color));
        g.FillEllipse(&dot, left, top + 10 * u, 10 * u, 10 * u);
        label(RectF(left + 19 * u, top, col - 24 * u, 29 * u),
              deviceText(*d.alias ? d.alias : *d.name ? d.name : "Equipo"), 17, kTexto, true);
        label(RectF(left + 19 * u, top + 29 * u, col - 22 * u, 24 * u),
              formatear_codigo(d.code), 16, accent(), true);
        // Entrada 044: «Vinculado» si es de tu cuenta; si no, botón para vincularlo.
        if (d.linked >= 0 && col > 230 * u) {
            const RectF chip(left + 19 * u + 116 * u, top + 30 * u, std::min(104 * u, col - 140 * u), 22 * u);
            if (d.linked == 1) {
                GraphicsPath path;
                redondeado(path, chip.X, chip.Y, chip.Width, chip.Height, 11 * u);
                SolidBrush fill(rgb(kVerde, 28));
                g.FillPath(&fill, &path);
                label(chip, L"Vinculado", 12, kVerde, true, StringAlignmentCenter);
            } else {
                row.link = chip;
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
        devices.rows.push_back(row);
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
