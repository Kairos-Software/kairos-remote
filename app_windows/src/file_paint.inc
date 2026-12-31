// Coordenadas lógicas del gestor, compartidas por el dibujo y las zonas activas.
    static std::wstring sizeText(uint64_t bytes) {
        const wchar_t* units[] = {L"B", L"KB", L"MB", L"GB", L"TB"};
        unsigned i = 0;
        double value = static_cast<double>(bytes);
        while (value >= 1024 && i < 4) { value /= 1024; ++i; }
        wchar_t text[48];
        swprintf_s(text, value < 100 && i ? L"%.1f %s" : L"%.0f %s", value, units[i]);
        for (auto& c : text) { if (!c) break; if (c == '.') c = ','; }
        return text;
    }
    static std::wstring localTime(uint64_t value) {
        const FILETIME utc{static_cast<DWORD>(value), static_cast<DWORD>(value >> 32)};
        SYSTEMTIME time{}, local{};
        if (!value || !FileTimeToSystemTime(&utc, &time) || !SystemTimeToTzSpecificLocalTime(nullptr, &time, &local)) return {};
        wchar_t text[40];
        swprintf_s(text, L"%02u/%02u/%04u %02u:%02u", local.wDay, local.wMonth, local.wYear, local.wHour, local.wMinute);
        return text;
    }
    static void label(Graphics& g, const std::wstring& value, RectF box, REAL size, uint32_t color = kTexto,
                      bool bold = false, StringAlignment align = StringAlignmentNear) {
        texto(g, value, L"Segoe UI", bold ? FontStyleBold : FontStyleRegular, size, color, box, align, true);
    }
    static void fill(Graphics& g, RectF box, uint32_t color, BYTE alpha = 255, REAL radius = 0) {
        SolidBrush b(rgb(color, alpha));
        if (!radius) g.FillRectangle(&b, box);
        else {
            GraphicsPath path;
            redondeado(path, box.X, box.Y, box.Width, box.Height, radius);
            g.FillPath(&b, &path);
        }
    }
    static void symbol(Graphics& g, int action, REAL x, REAL y, REAL size, uint32_t color) {
        const auto state = g.Save();
        g.TranslateTransform(x, y);
        g.ScaleTransform(size / 24, size / 24);
        Pen pen(rgb(color), 1.8f);
        pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound);
        pen.SetLineJoin(LineJoinRound);
        auto line = [&](int a, int b, int c, int d) { g.DrawLine(&pen, a, b, c, d); };
        switch (action) {
        case Up: line(12, 21, 12, 4); line(5, 11, 12, 4); line(12, 4, 19, 11); break;
        case Menu: line(6, 9, 12, 15); line(12, 15, 18, 9); break;
        case Refresh:
            g.DrawArc(&pen, 4, 4, 16, 16, -45, 295);
            line(13, 7, 19, 7); line(19, 7, 19, 1); break;
        case Trash:
            line(4, 6, 20, 6); line(9, 3, 15, 3); line(6, 6, 7, 21); line(7, 21, 17, 21);
            line(17, 21, 18, 6); line(10, 10, 10, 17); line(14, 10, 14, 17); break;
        case Rename:
            line(4, 16, 16, 4); line(16, 4, 20, 8); line(20, 8, 8, 20);
            line(8, 20, 3, 21); line(3, 21, 4, 16); line(13, 7, 17, 11); break;
        case 101:
            line(5, 2, 14, 2); line(14, 2, 19, 7); line(19, 7, 19, 22); line(19, 22, 5, 22);
            line(5, 22, 5, 2); line(14, 2, 14, 7); line(14, 7, 19, 7);
            line(9, 12, 15, 12); line(9, 16, 13, 16); break;
        case 102:
            g.DrawRectangle(&pen, 2, 12, 20, 8);
            line(2, 12, 5, 4); line(5, 4, 19, 4); line(19, 4, 22, 12); line(16, 16, 18, 16); break;
        case NewFolder: case 100: {
            PointF points[] = {{2, 5}, {9, 5}, {12, 8}, {22, 8}, {22, 20}, {2, 20}, {2, 5}};
            SolidBrush glass(rgb(color, 36));
            g.FillPolygon(&glass, points, 7);
            g.DrawLines(&pen, points, 7);
            if (action == NewFolder) { line(9, 14, 15, 14); line(12, 11, 12, 17); }
            break;
        }
        default:
            dibujarIcono(g, action == Home ? IcoInicio : action == Back || action == Download ? IcoBack :
                         action == Upload ? IcoFlecha : IcoCruz, 0, 0, 24, color);
        }
        g.Restore(state);
    }

    void button(Graphics& g, RectF box, int action, const std::wstring& text = {}, int side = -1, bool primary = false) {
        hits.push_back({box, action, side});
        const bool hot = box.Contains(mouse);
        if (primary) {
            botonMarca(g, box, text, action == Download ? IcoBack : action == Upload ? IcoFlecha : IcoCheck,
                       true, hot, 13);
            return;
        }
        const auto tint = action == Trash || action == Cancel ? 0xff8799u : kTexto;
        fill(g, box, hot ? kAcento : 0x86bfff, hot ? 45 : 18, 7);
        if (action == Keep || action == Skip || action == Replace || action == Dismiss || action == All) {
            label(g, text, box, 13, action == All && all ? kAcento : tint, true, StringAlignmentCenter);
            return;
        }
        symbol(g, action, box.X + (text.empty() ? (box.Width - 18) / 2 : 10), box.Y + (box.Height - 18) / 2,
               18, hot ? kAcento : tint);
        if (!text.empty()) label(g, text, RectF(box.X + 33, box.Y, box.Width - 35, box.Height), 12.5f, tint, true);
    }

    void paintPanel(Graphics& g, int side, RectF card) {
        auto& p = panes[side];
        const bool compact = card.Width < 505;
        const REAL x = card.X + 12, y = card.Y, w = card.Width - 24;
        const auto tint = side ? 0x64abffu : kAcento;
        p.card = card;
        tarjetaVidrio(g, card, 16, active == side ? kAcento : tint, active == side);
        anilloMarca(g, x + 23, y + 34, 38, true);
        label(g, side ? L"Equipo remoto" : L"Este equipo", {x + 53, y + 8, w - 180, 27}, compact ? 16.f : 18.f, kTexto, true);
        label(g, p.device + L"   ·   " + p.code, {x + 53, y + 34, w - 178, 21}, compact ? 11.5f : 13.f, tint);
        button(g, {x + w - 118, y + 16, 118, 36}, side ? Download : Upload,
               side ? L"Descargar" : L"Cargar", side, true);
        for (int i = 0; i < 4; ++i) button(g, {x + i * 34.f, y + 66, 30, 32}, Back + i, {}, side);
        p.address = {x + 138, y + 66, w - 138, 32};
        fill(g, p.address, 0x030e22, 220, 7);
        RectF input = p.address;
        input.Width -= 32;
        hits.push_back({input, Address, side});
        const auto& path = p.loading ? p.pending : p.path;
        label(g, path.empty() ? L"Inicio" : path, {input.X + 6, input.Y, input.Width - 8, 32}, 12.5f);
        button(g, {x + w - 30, y + 66, 30, 32}, Menu, {}, side);
        p.header = {x - 4, y + 109, w + 8, 30};
        fill(g, p.header, 0x07152b, 210, 6);
        const REAL right = x + w - 7;
        p.columns[4] = right;
        p.columns[3] = right - (compact ? 109 : card.Width > 590 ? 163 : 131);
        p.columns[2] = p.columns[3] - (compact ? 56 : 80);
        p.columns[1] = p.columns[2] - (compact ? 59 : 85);
        p.columns[0] = x;
        const wchar_t* titles[] = {L"Nombre", L"Tipo", L"Tamaño", card.Width > 590 ? L"Fecha de modificación" : L"Fecha"};
        for (int col = 0; col < 4; ++col) {
            const REAL start = p.columns[col], span = p.columns[col+1] - start;
            label(g, titles[col], {start, p.header.Y, span, 30}, compact ? 10.5f : 12.f,
                  col == p.column ? kAcento : kTenue, true);
            if (col == p.column) {
                const REAL px = start + std::min(span - 9, measureText(g, titles[col], L"Segoe UI", FontStyleBold,
                                                        compact ? 10.5f : 12.f).Width + 3);
                const REAL py = p.header.Y + 15, d = p.descending ? 2.f : -2.f;
                Pen mark(rgb(kAcento), 1.4f);
                g.DrawLine(&mark, px - 3, py - d, px, py + d);
                g.DrawLine(&mark, px, py + d, px + 3, py - d);
            }
        }
        p.list = {x - 4, y + 141, w + 8, card.Height - 175};
        p.visible = std::max(1, static_cast<int>(p.list.Height / rowHeight));
        p.first = std::min(p.first, p.limit());
        p.track = p.thumb = {};
        if (p.loading || !p.error.empty() || p.rows.empty()) {
            label(g, p.loading ? L"Cargando…" : !p.error.empty() ? p.error : L"Carpeta vacía",
                  p.list, 14, p.error.empty() ? kTenue : 0xffa2b2, false, StringAlignmentCenter);
        } else {
            const wchar_t* kinds[] = {L"Archivo", L"Carpeta", L"Disco fijo", L"Extraíble", L"Red", L"Carpeta"};
            for (int i = p.first; i < std::min(p.count(), p.first + p.visible); ++i) {
                const auto& row = p.rows[i];
                const REAL top = p.list.Y + (i - p.first) * rowHeight;
                RectF box(p.list.X, top, p.list.Width - 7, rowHeight - 1);
                if (p.selected[i] || box.Contains(mouse)) {
                    fill(g, box, tint, p.selected[i] ? 45 : 18, 6);
                    if (p.selected[i]) fill(g, {box.X, top + 5, 3, rowHeight - 10}, tint, 255, 1);
                }
                const bool file = row.kind == transfer::File, drive = row.kind >= transfer::Fixed && row.kind < transfer::Shortcut;
                symbol(g, file ? 101 : drive ? 102 : 100, x + 3, top + (rowHeight - 18) / 2, 18,
                       file ? 0x8eb5e8 : drive ? kAcento : 0xffc566);
                const REAL fontSize = compact ? 11.f : 13.f;
                label(g, row.name, {x + 26, top, p.columns[1] - x - 29, rowHeight}, fontSize, kTexto);
                label(g, kinds[row.kind], {p.columns[1], top, p.columns[2] - p.columns[1], rowHeight}, fontSize, kTenue);
                if (file) label(g, sizeText(row.size), {p.columns[2], top, p.columns[3] - p.columns[2], rowHeight}, fontSize);
                label(g, localTime(row.modified), {p.columns[3], top, p.columns[4] - p.columns[3], rowHeight},
                      compact ? 10.5f : 12.5f, kTenue);
            }
            if (p.limit()) {
                p.track = {x + w - 3, p.list.Y, 5, p.list.Height};
                const REAL h = std::max(24.f, p.track.Height * p.visible / p.count());
                p.thumb = {p.track.X, p.track.Y + (p.track.Height - h) * p.first / p.limit(), 5, h};
                fill(g, p.track, 0x81a9dc, 30, 2);
                fill(g, p.thumb, tint, 175, 2);
            }
        }
        const REAL bottom = card.GetBottom() - 32;
        fill(g, {x, bottom, w, 1}, 0x608dc4, 55);
        label(g, std::to_wstring(p.count()) + L" elementos" +
              (p.marked() ? L"   ·   Selección " + std::to_wstring(p.marked()) : L""),
              {x, bottom, w - 118, 30}, 11.5f, kTenue);
        if (p.clipped) label(g, L"Lista recortada", {right - 109, bottom, 115, 30}, 12, kAmbar, true, StringAlignmentFar);
        if (moved && dragging == 1 - side && card.Contains(mouse)) {
            fill(g, p.list, 0x061e3b, 226, 8);
            label(g, p.path.empty() ? L"Abrí una carpeta" : L"Soltá para copiar aquí", p.list, 16, kAcento, true, StringAlignmentCenter);
        }
    }

    void paint(HDC dc, REAL w, REAL h, REAL dpi) {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintClearTypeGridFit);
        scale = std::min(dpi, std::min(w / 746, h / 450));
        if (scale <= 0) return;
        width = w / scale;
        height = h / scale;
        g.ScaleTransform(scale, scale);
        hits.clear();
        const bool narrow = width < 950;
        rowHeight = narrow ? 28.f : 33.f;
        const REAL m = narrow ? 12.f : 22.f, gap = narrow ? 10.f : 16.f;
        const REAL half = (width - 2 * m - gap) / 2;
        LinearGradientBrush base(RectF(0, 0, width, height), rgb(kFondo), rgb(0x0a2243), 325.f);
        g.FillRectangle(&base, RectF(0, 0, width, height));
        const REAL top = narrow ? 61.f : 75.f;
        const REAL bottom = height - m - 87;
        symbol(g, 100, m, (top - 29) / 2, 29, kAcento);
        label(g, L"Gestor de archivos", {m + 37, 0, width - 485, top}, narrow ? 19.f : 23.f, kTexto, true);
        const REAL by = (top - 34) / 2, right = width - m;
        button(g, {right - 427, by, 136, 34}, NewFolder, L"Nueva carpeta");
        button(g, {right - 283, by, 117, 34}, Rename, L"Renombrar");
        button(g, {right - 158, by, 102, 34}, Trash, L"Eliminar");
        button(g, {right - 36, by, 36, 34}, Close);
        for (int side = 0; side < 2; ++side)
            paintPanel(g, side, {m + side * (half + gap), top, half, bottom - top - gap});
        tarjetaVidrio(g, {m, bottom, width - 2 * m, 87}, 15, kAcento);
        const REAL x = m + 17, qw = width - 2 * x;
        label(g, L"Transferencias" + (queue.empty() ? std::wstring{} : L"  ·  " + std::to_wstring(queue.size())),
              {x, bottom + 7, 175, 26}, 14, kTexto, true);
        if (!queue.empty() || !dropped.empty()) button(g, {right - 124, bottom + 16, 109, 34}, Cancel, L"Cancelar");
        if (!queue.empty()) {
            const auto& item = queue.front();
            const auto name = progress.id ? progress.name : item.path.substr(item.path.rfind(L'\\') + 1);
            const auto direction = item.op == KR_FILE_GET ? L"Descargando" : item.op == KR_FILE_BEGIN ? L"Cargando" : L"Procesando";
            label(g, std::wstring(direction) + L"   ·   " + name, {x + 175, bottom + 7, qw - 300, 26}, 13, kAcento, true);
            const auto& p = progress;
            const auto rate = p.bytes * 1000ull / std::max<ULONGLONG>(1, GetTickCount64() - p.started);
            const REAL fraction = p.total ? static_cast<REAL>(p.bytes) / p.total : 0;
            const auto detail = p.total ? std::to_wstring(p.bytes * 100ull / p.total) + L" %    ·    " +
                sizeText(p.bytes) + L" de " + sizeText(p.total) + L"    ·    " + sizeText(rate) + L"/s" +
                (rate ? L"    ·    " + std::to_wstring((p.total - p.bytes + rate - 1) / rate) + L" s restantes" : L"")
                : L"Preparando…";
            label(g, detail, {x, bottom + 34, qw - 125, 23}, 12, kTenue);
            if (queue.size() > 1 && width > 1050) {
                const auto& next = queue[1].path;
                label(g, L"Siguiente   ·   " + next.substr(next.rfind(L'\\') + 1),
                      {x + qw - 466, bottom + 34, 321, 23}, 12, kTenue, false, StringAlignmentFar);
            }
            fill(g, {x, bottom + 65, qw, 6}, 0x243e61, 255, 3);
            if (fraction * qw > 6) fill(g, {x, bottom + 65, qw * fraction, 6}, kAcento, 255, 3);
        } else label(g, status.empty() ? L"Seleccioná elementos y abrí la carpeta de destino en el otro panel." : status,
                     {x, bottom + 35, qw - 120, 32}, 13, status.empty() ? kTenue : kAcento);
        if (prompt) {
            hits.clear();
            fill(g, {0, 0, width, height}, kFondo, 180);
            const REAL left = (width - 500) / 2, y = (height - 208) / 2;
            tarjetaVidrio(g, {left, y, 500, 208}, 16, kAcento, true);
            label(g, prompt == Replace ? L"Ya existe en el destino" : prompt == Trash ? L"Enviar a la Papelera" :
                  prompt == Rename ? L"Renombrar" : L"Nueva carpeta", {left + 23, y + 14, 451, 32}, 19, kTexto, true);
            label(g, question, {left + 23, y + 48, 454, 30}, 14, kTenue);
            if (prompt == Replace) {
                label(g, L"Las carpetas se combinan al reemplazar.", {left + 222, y + 85, 262, 46}, 11.5f, kTenue);
                button(g, {left + 22, y + 92, 190, 32}, All, all ? L"Aplicar a todos · Sí" : L"Aplicar a todos · No");
                button(g, {left + 22, y + 151, 142, 35}, Replace, L"Reemplazar");
                button(g, {left + 175, y + 151, 111, 35}, Skip, L"Omitir");
                button(g, {left + 297, y + 151, 181, 35}, Keep, L"Mantener ambos");
            } else {
                editBox = {left + 24, y + 87, 450, 30};
                if (prompt == Trash)
                    label(g, L"Windows puede eliminarlo definitivamente si no cabe en la Papelera.",
                          {left + 23, y + 85, 460, 46}, 12, kAmbar);
                else fill(g, editBox, 0x051123, 255, 6);
                button(g, {left + 190, y + 151, 126, 35}, Dismiss, L"Cancelar");
                button(g, {left + 328, y + 151, 150, 35}, Confirm, prompt == Trash ? L"Eliminar" : L"Aceptar", -1, true);
            }
        }
    }
