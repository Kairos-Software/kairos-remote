void drawSwitch(Graphics& g, RectF r, bool on) {
    GraphicsPath path;
    redondeado(path, r.X, r.Y, r.Width, r.Height, r.Height / 2);
    SolidBrush fill(rgb(on ? accent() : 0x344968)), dot(rgb(on ? 0x052339 : kTexto));
    g.FillPath(&fill, &path);
    const REAL pad = r.Height * .14f, size = r.Height - pad * 2;
    g.FillEllipse(&dot, r.X + (on ? r.Width - r.Height : 0) + pad, r.Y + pad, size, size);
}

RectF paintOwnDevice(Graphics& g, RectF box, REAL u, const Vista& view, bool settings);
std::wstring accountNotice(const Vista& v);

void paintPreferences(Graphics& g, REAL w, REAL h, REAL top, REAL scale, REAL dpi = escalaDe(g_principal),
                      const Vista& v = leer_vista()) {
    const bool narrow = w < 680;
    const REAL u = std::clamp(std::min({std::max(scale, dpi), w / 790.f, h / 570.f}), .88f, 1.65f);
    const REAL pad = narrow ? 10.f : 24.f * u;
    const REAL total = std::min(w - pad * 2, 1100.f * u), left = (w - total) / 2;
    const REAL nav = narrow ? total / 2 : std::min(235.f * u, total * .25f);
    const REAL step = narrow ? std::min(42.f, (h - top) * .30f / 4) : std::min(55.f * u, (h - top - pad * 2) / SectionCount);
    auto label = [&](RectF r, const std::wstring& t, REAL size, uint32_t color, bool bold = false,
                     StringAlignment align = StringAlignmentNear) {
        const INT style = bold ? FontStyleBold : FontStyleRegular;
        texto(g, t, L"Segoe UI", style, std::max(10.f, ajustar(g, t, L"Segoe UI", style, size, r.Width)),
              color, r, align);
    };
    backBox = RectF(left, (top - 36) / 2, 114, 36);
    botonMarca(g, backBox, L"Inicio", IcoBack, false, false, 14.f);
    label(RectF(left + 130, 0, total - 130, top), L"Ajustes", 19.f * u, kTexto, true);
    const Ico icons[] = {IcoAjustes, IcoFavoritos, IcoCandado, IcoRecibir, IcoEquipo, IcoServidor, IcoInicio};
    for (int n = 0; n < SectionCount; ++n) {
        const int i = sectionOrder[n];
        RectF r(left + (narrow ? (n % 2) * nav : 0), top + pad + (narrow ? n / 2 : n) * step, nav - 5, step - 3);
        groupBox[i] = r;
        const bool active = selected == i;
        if (active) {
            GraphicsPath path;
            redondeado(path, r.X, r.Y, r.Width, r.Height, 10);
            LinearGradientBrush glow(r, rgb(accent(), 52), rgb(kAzul, 16), LinearGradientModeHorizontal);
            g.FillPath(&glow, &path);
            Pen edge(rgb(accent(), 100), 1.f);
            g.DrawPath(&edge, &path);
        }
        const REAL ic = std::min(19.f * u, r.Height * .65f);
        dibujarIcono(g, icons[i], r.X + 11, r.Y + (r.Height - ic) / 2, ic, active ? accent() : kTenue);
        label(RectF(r.X + ic + 21, r.Y, r.Width - ic - 25, r.Height), groups[i].name, 15 * u,
              active ? kTexto : kTenue, active);
    }
    const REAL x = narrow ? left : left + nav + pad, width = total - (x - left);
    const REAL y = top + pad + (narrow ? 4 * step + 5 : 0);
    const bool pending = pendingPreferences();
    const REAL room = h - y - pad;
    const REAL bar = pending ? std::min(70 * u, room * .22f) : 0;
    const REAL title = std::min(55.f * u, room * .13f);
    const REAL noteHeight = std::min(32 * u, room * .10f);
    int rows = 0;  // entrada 050: Seguridad también tiene cuatro opciones
    for (const auto& field : groups[selected].fields) rows += field.key != nullptr;
    rows = std::max(rows, 3);
    const REAL aboutNote = settingsMessage.empty() ? 0 : noteHeight;
    const REAL aboutRoom = room - title - bar - aboutNote;
    const REAL line = selected == About ? std::min(84 * u, aboutRoom * .19f)
                                        : std::min(102.f * u, (room - title - bar - noteHeight) / rows);
    label(RectF(x + 3, y, width - 6, title), groups[selected].name, 22 * u, kTexto, true);
    for (int i = 0; i < 4; ++i) {
        fieldBox[i] = {};
        const auto& field = groups[selected].fields[i];
        if (!field.key) continue;
        RectF r(x, y + title + i * line, width, line - std::min(12.f, line * .12f));
        fieldBox[i] = r;
        tarjetaVidrio(g, r, 13 * u, focused == i ? accent() : 0x5279ac, focused == i);
        std::wstring caption = field.caption, desc = field.description, value = field.values[field.draft];
        if (selected == General && i == 1 && isInstalled) value = L"Instalado";
        if (selected == Account && !v.account.empty()) {
            caption = L"Sesión de " + (v.name.empty() ? v.account : v.name + L" (" + v.account + L")");
            desc = L"Podés ver y administrar tus equipos.";
            value = L"Cerrar sesión";
        }
        if (selected == Account && v.accountBusy) value = L"En curso…";
        if (selected == About && i == 1) {  // entrada 047: estado de la búsqueda de actualizaciones
            if (!v.updateMessage.empty()) desc = v.updateMessage;
            if (v.updateBusy) value = L"En curso…";
        }
        const bool toggle = !wcscmp(field.values[0], L"No");
        const bool chatField = selected == Privacy && i == chatNameField;
        const bool name = (selected == General && i == nameField) || chatField;
        const REAL inset = narrow ? 10.f : 18.f * u;
        const REAL action = toggle ? 48 * u : std::min((name ? 102 : 204) * u, width * .43f);
        const REAL available = width - 3 * inset - action;
        const bool stacked = name && available < 300 * u;
        const REAL cap = name && !stacked ? std::min(198 * u, available * .56f) : available;
        const bool detail = stacked || (r.Height >= 55 && (name || cap > 205));
        if (!detail && selected == About && i == 1 && !v.updateMessage.empty()) caption = v.updateMessage;
        label(RectF(x + inset, r.Y + (detail ? r.Height * .10f : 0), cap, detail ? r.Height * .4f : r.Height),
              caption, 16 * u, kTexto, true);
        if (detail && !stacked) label(RectF(x + inset, r.Y + r.Height * .49f, cap, r.Height * .37f), desc, 13 * u, kTenue);
        const REAL right = x + width - inset;
        if (name) {
            const RectF area = stacked ? RectF(x + inset, r.Y + r.Height * .5f, cap, r.Height * .46f) :
                RectF(x + inset + cap, r.Y + (r.Height - 23 * u) / 2, available - cap, 23 * u);
            const std::wstring shown = chatField ? (draftChatName.empty() ? (draftName.empty() ? systemName : draftName) : draftChatName)
                                                 : (draftName.empty() ? systemName : draftName);
            texto(g, shown, L"Segoe UI", FontStyleRegular, 14 * u,
                  kTexto, area, stacked ? StringAlignmentNear : StringAlignmentFar);
        }
        if (toggle) {
            const REAL d = std::min(23 * u, r.Height * .54f);
            drawSwitch(g, RectF(right - d * 2, r.Y + (r.Height - d) / 2, d * 2, d), field.draft != 0);
        } else {
            const REAL height = std::min(38 * u, r.Height * .75f);
            RectF button(right - action, r.Y + (r.Height - height) / 2, action, height);
            GraphicsPath outline;
            redondeado(outline, button.X, button.Y, button.Width, button.Height, 9 * u);
            SolidBrush fill(rgb(accent(), 24));
            g.FillPath(&fill, &outline);
            button.Inflate(-4.f, 0.f);
            label(button, value, 13.5f * u, accent(), true, StringAlignmentCenter);
        }
    }
    if (selected == About) {
        const std::string ver = kr_version();
        const std::wstring running(ver.begin(), ver.end());
        const REAL banner = std::min(72 * u, aboutRoom * .14f);
        RectF box(x, y + title + 2 * line, width, banner);
        tarjetaVidrio(g, box, 15 * u, accent());
        if (banner >= 58 * u) {
            label(RectF(x, box.Y, width, banner * .55f), L"Kairos Remote para Windows", 19 * u, kTexto, true, StringAlignmentCenter);
            label(RectF(x, box.Y + banner * .5f, width, banner * .46f), L"Grupo Kairos  ·  Versión " + running,
                  15 * u, accent(), false, StringAlignmentCenter);
        } else {
            label(RectF(x + 8, box.Y, width - 16, banner), L"Kairos Remote para Windows  ·  Grupo Kairos  ·  Versión " + running,
                  14 * u, accent(), true, StringAlignmentCenter);
        }
        const REAL start = box.GetBottom() + std::min(11 * u, aboutRoom * .035f);
        paintHistory(g, RectF(x, start, width, h - pad - bar - aboutNote - start), u, running);
    }
    const bool signedIn = selected == Account && !v.account.empty();
    if (signedIn) {
        const RectF box(x, y + title + line, width,
                        std::min(2 * line - 4 * u, (width < 565 * u ? 124 : 90) * u));
        fieldBox[1] = paintOwnDevice(g, box, std::min(u, box.Height / 96), v, true);
    }
    const auto note = signedIn ? accountNotice(v) :
        selected == Account && settingsMessage.empty() ? v.accountMessage : settingsMessage;
    const REAL noteY = selected == About ? h - pad - bar - aboutNote :
        signedIn ? y + title + line + std::min(2 * line, (width < 565 * u ? 128 : 94) * u) :
        y + title + (selected == Account ? 1 : rows) * line;
    label(RectF(x, noteY, width, noteHeight),
          note, 14 * u, note == L"Cambios guardados" ? kVerde : kTenue);
    applyBox = discardBox = {};
    if (pending) {
        const RectF strip(x, h - pad - bar, width, bar);
        tarjetaVidrio(g, strip, 13 * u, accent());
        const REAL gap = std::min(12 * u, bar * .16f), height = bar - 2 * gap;
        const REAL unit = std::min({u, (width - 3 * gap) / 350, height / 34});
        applyBox = RectF(strip.GetRight() - gap - 204 * unit, strip.Y + gap, 204 * unit, height);
        discardBox = RectF(applyBox.X - gap - 146 * unit, strip.Y + gap, 146 * unit, height);
        if (discardBox.X - x > 168 * u)
            label(RectF(x + 18 * u, strip.Y, discardBox.X - x - 26 * u, bar), L"Cambios sin aplicar", 14 * u, kTexto, true);
        botonMarca(g, discardBox, L"Descartar", IcoCruz, false, focused == discardFocus, 15 * unit);
        botonMarca(g, applyBox, L"Aplicar cambios", IcoCheck, true, focused == applyFocus, 15 * unit);
    }
}
