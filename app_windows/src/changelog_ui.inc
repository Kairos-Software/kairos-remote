// El desplazamiento se mide en líneas completas. Así también se puede leer un
// resumen que ocupe más que la altura disponible en una ventana pequeña.
struct HistoryLine {
    const ReleaseEntry* entry;
    std::wstring text;
    bool heading, current;
};
struct HistoryLayout {
    RectF card, body;
    REAL height = 0, font = 0, dateWidth = 0;
    int first = 0, visible = 0;
    std::vector<HistoryLine> lines;

    int limit() const { return std::max(0, static_cast<int>(lines.size()) - visible); }
    RectF row(int i) const { return RectF(body.X, body.Y + i * height, body.Width, height); }
};
HistoryLayout history;

bool scrollHistory(REAL x, REAL y, int delta) {
    if (!history.card.Contains(x, y) || !delta) return false;
    const int step = std::min(3, std::max(1, history.visible - 1));
    const int next = std::clamp(history.first + (delta > 0 ? -step : step), 0, history.limit());
    if (next == history.first) return false;
    history.first = next;
    return true;
}

void paintHistory(Graphics& g, RectF card, REAL u, const std::wstring& running) {
    auto& list = history;
    list.card = card;
    list.lines.clear();
    if (card.Height < 42 || card.Width < 160) return;
    tarjetaVidrio(g, card, 13 * u, accent());
    const REAL pad = std::min(18 * u, card.Width * .045f);
    const REAL title = std::min(42 * u, card.Height * .35f);
    list.body = RectF(card.X + pad, card.Y + title, card.Width - 2 * pad - 6 * u, card.Height - title - 8 * u);
    list.font = std::max(11.f, 14 * u);
    list.height = std::ceil(23 * u);
    list.visible = static_cast<int>(list.body.Height / list.height);
    const REAL left = list.body.X, width = list.body.Width;
    list.dateWidth = std::ceil(measureText(g, kChangelog[0].published, L"Segoe UI", FontStyleRegular, list.font).Width + 8 * u);
    texto(g, L"Historial de versiones", L"Segoe UI", FontStyleBold, std::min(17 * u, title * .63f), kTexto,
          RectF(left, card.Y, width, title), StringAlignmentNear, true);
    for (const auto& entry : kChangelog) {
        const bool current = running == entry.version;
        list.lines.push_back({&entry, std::wstring(entry.version) + (current ? L"   ·   Actual" : L""), true, current});
        std::wstring line;
        const std::wstring summary = entry.summary;
        for (size_t start = 0; start < summary.size();) {
            const size_t end = summary.find(L' ', start);
            const auto word = summary.substr(start, end - start);
            const auto next = line.empty() ? word : line + L" " + word;
            if (!line.empty() && measureText(g, next, L"Segoe UI", FontStyleRegular, list.font).Width > width) {
                list.lines.push_back({&entry, line, false, false});
                line = word;
            } else line = next;
            if (end == summary.npos) break;
            start = end + 1;
        }
        list.lines.push_back({&entry, line, false, false});
    }
    list.first = std::clamp(list.first, 0, list.limit());
    const int count = static_cast<int>(list.lines.size());
    Pen separator(rgb(kLinea, 160), 1);
    for (int i = 0; i < list.visible && list.first + i < count; ++i) {
        const auto& line = list.lines[list.first + i];
        const RectF r = list.row(i);
        if (line.heading) {
            if (i) g.DrawLine(&separator, left, r.Y, r.GetRight(), r.Y);
            const REAL room = width - list.dateWidth;
            const REAL size = ajustar(g, line.text, L"Segoe UI", FontStyleBold, list.font + u, room);
            texto(g, line.text, L"Segoe UI", FontStyleBold, size, line.current ? kVerde : accent(),
                  RectF(left, r.Y, room, r.Height), StringAlignmentNear, true);
            texto(g, line.entry->published, L"Segoe UI", FontStyleRegular, list.font, kTenue,
                  RectF(left + room, r.Y, list.dateWidth, r.Height), StringAlignmentFar, true);
        } else texto(g, line.text, L"Segoe UI", FontStyleRegular, list.font, kTexto, r, StringAlignmentNear, true);
    }
    if (list.limit() && list.visible > 0) {
        const REAL track = list.body.Height, thumb = std::max(12 * u, track * list.visible / count);
        SolidBrush rail(rgb(kLinea)), handle(rgb(accent(), 175));
        const REAL x = card.GetRight() - 10 * u;
        g.FillRectangle(&rail, x, list.body.Y, 3 * u, track);
        g.FillRectangle(&handle, x, list.body.Y + (track - thumb) * list.first / list.limit(), 3 * u, thumb);
    }
}
