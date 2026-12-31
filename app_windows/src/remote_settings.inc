// Las claves de red no son índices arbitrarios de la interfaz ni nombres de claves INI.
// 055, decisión del propietario: todo se edita desde la sesión (con permiso de control) salvo la instalación (2),
// que solo se informa, y el acceso (8), que se cambia con la operación ACCESS. Cuenta queda afuera.
struct RemoteOption { int section, field; bool editable; };
constexpr RemoteOption remoteOptions[] = {
    {-1,-1,false}, {General,0,true}, {General,1,false}, {General,2,true},
    {Appearance,0,true}, {Appearance,1,true}, {Appearance,2,true},
    {Security,0,true}, {Security,1,false}, {Security,2,true}, {Security,3,true},
    {Privacy,0,true}, {Privacy,1,true}, {Privacy,2,true},
    {Display,0,true}, {Display,1,true}, {About,0,true}, {General,3,true}
};
constexpr int remoteSections[] = {General, Security, Display, Privacy, Appearance, About};
bool editRemoteName(std::wstring& value);
struct RemoteAccessEdit { bool change = false, remove = false; char password[129]{}; ~RemoteAccessEdit() { SecureZeroMemory(password, sizeof password); } };
bool editRemoteAccess(bool configured, RemoteAccessEdit& edit);

// Equipo asistido: fija o quita la contraseña de acceso como el diálogo local (prueba y envío al panel, 054).
std::wstring applyRemoteAccess(const kr_msg_settings& m) {
    const uint32_t code = leer_vista().codigo;
    if (m.op != KR_SETTINGS_ACCESS || !code) return L"Pedido inválido.";
    const size_t size = std::strlen(m.detail);
    if (!size) {
        uint8_t proof[32]{};
        const bool had = load_access(g_config.carpeta, code, proof);
        SecureZeroMemory(proof, sizeof proof);
        return !had || change_access(code, nullptr, "") ? L"Acceso con contraseña desactivado" : L"No se pudo desactivar el acceso.";
    }
    const std::wstring wide = chatText(m.detail);
    if (wide.size() < 8) return L"Usá al menos 8 caracteres.";
    uint8_t proof[32]{};
    const bool ok = kr_access_proof(m.detail, size, code, proof) == KR_OK && change_access(code, proof, m.detail);
    SecureZeroMemory(proof, sizeof proof);
    return ok ? L"Contraseña de acceso guardada" : L"No se pudo guardar el acceso para este ID.";
}
void drawSwitch(Graphics& g, RectF r, bool on);

void addSetting(kr_msg_settings& m, int key, int value) {
    m.pairs[m.size++] = static_cast<uint8_t>(key);
    m.pairs[m.size++] = static_cast<uint8_t>(value);
}

kr_msg_settings currentSettings(const kr_msg_settings* request = nullptr, const std::wstring& result = {}) {
    kr_msg_settings reply{};
    reply.op = request ? KR_SETTINGS_RESULT : KR_SETTINGS_VALUES;
    strcpy_s(reply.detail, request ? utf8(result).c_str() : kr_version());
    for (int key = 1; key <= 17; ++key) {
        if (request) {
            size_t i = 0;
            while (i < request->size && request->pairs[i] != key) i += 2;
            if (i == request->size) continue;
        }
        const auto option = remoteOptions[key];
        int value = groups[option.section].fields[option.field].value;
        if (key == 2) value = isInstalled;
        if (key == 8) {
            uint8_t proof[32]{};
            value = load_access(g_config.carpeta, leer_vista().codigo, proof);
            SecureZeroMemory(proof, sizeof proof);
        }
        if (key == 17) strcpy_s(reply.name, utf8(savedName).c_str());
        addSetting(reply, key, value);
    }
    return reply;
}

// El lote se confirma en un solo Aplicar. No mezclar con borradores del usuario local.
std::wstring applyRemote(const kr_msg_settings& m, bool (*update)(SessionOptions) = update_session_options) {
    if (pendingPreferences()) return L"Hay cambios locales sin guardar.";
    if (m.op != KR_SETTINGS_APPLY || !m.size || m.size > sizeof m.pairs || m.size % 2)
        return L"Pedido inválido.";
    auto name = chatText(m.name);
    if (!normalizeDeviceName(name) || utf8(name) != m.name) return L"Nombre inválido.";
    bool seen[18]{};
    for (size_t i = 0; i < m.size; i += 2) {
        const int key = m.pairs[i], value = m.pairs[i+1];
        if (!key || key > 17 || seen[key] || !remoteOptions[key].editable) return L"Opción no permitida.";
        seen[key] = true;
        const auto option = remoteOptions[key];
        if (value >= 5 || !groups[option.section].fields[option.field].values[value]) return L"Valor inválido.";
    }
    const auto oldMessage = settingsMessage;
    const int oldFocus = focused;
    for (size_t i = 0; i < m.size; i += 2) {
        const auto option = remoteOptions[m.pairs[i]];
        if (m.pairs[i] == 17) draftName = name;
        else groups[option.section].fields[option.field].draft = m.pairs[i+1];
    }
    const bool ok = applyPreferences(update);
    const std::wstring result = ok ? L"Cambios guardados" : settingsMessage;
    if (!ok) discardPreferences();
    settingsMessage = oldMessage;
    focused = oldFocus;
    if (ok && g_principal) InvalidateRect(g_principal, nullptr, FALSE);
    return result;
}

struct RemoteSettings {
    bool visible = false, loaded = false, waiting = false, checking = false;
    int section = General;
    std::array<int,18> values{}, draft{};
    std::array<bool,18> known{};
    std::wstring name, editName, version, message;
    RectF back, apply, discard, nav[SectionCount], fields[4];
    ULONGLONG pendingSince = 0;

    void receive(const kr_msg_settings& m) {
        waiting = false;
        if (m.op == KR_SETTINGS_CHECKED) { message = chatText(m.detail); return; }
        if (m.op == KR_SETTINGS_VALUES) {
            known.fill(false);
            version = chatText(m.detail);
            message.clear();
            loaded = true;
        } else message = chatText(m.detail);
        for (size_t i = 0; i < m.size; i += 2) {
            const int key = m.pairs[i];
            known[key] = true;
            values[key] = m.pairs[i+1];
            if (m.op == KR_SETTINGS_VALUES) draft[key] = values[key];
            if (key == 17) {
                name = chatText(m.name);
                if (m.op == KR_SETTINGS_VALUES) editName = name;
            }
        }
    }
    bool dirty() const { return draft != values || editName != name; }
    kr_msg_settings changes() const {
        kr_msg_settings m{};
        m.op = KR_SETTINGS_APPLY;
        for (int key = 1; key <= 17; ++key) {
            if (!known[key] || !remoteOptions[key].editable) continue;
            if (key == 17 && name != editName) {
                strcpy_s(m.name, utf8(editName).c_str());
                addSetting(m, key, 0);
            } else if (draft[key] != values[key]) addSetting(m, key, draft[key]);
        }
        return m;
    }
    void request(uint32_t generation, uint32_t op) {
        kr_msg_settings m{};
        if (op == KR_SETTINGS_APPLY) m = changes();
        else m.op = op;
        waiting = send_settings(generation, m);
        pendingSince = GetTickCount64();
        message = !waiting ? L"No se pudo enviar el pedido." : op == KR_SETTINGS_CHECK ?
                  L"Buscando actualizaciones…" : op == KR_SETTINGS_GET ? L"Leyendo ajustes…" : L"Guardando cambios…";
    }
    void click(REAL x, REAL y, uint32_t generation) {
        if (back.Contains(x,y)) { visible = false; return; }
        for (int i : remoteSections) if (nav[i].Contains(x,y)) { section = i; return; }
        if (!loaded || waiting) return;
        if (dirty() && apply.Contains(x,y)) { request(generation, KR_SETTINGS_APPLY); return; }
        if (discard.Contains(x,y)) { editName = name; draft = values; message.clear(); return; }
        if (section == About && fields[1].Contains(x,y)) { request(generation, KR_SETTINGS_CHECK); return; }
        for (int k = 1; k <= 17; ++k) {
            const auto o = remoteOptions[k];
            if (o.section != section || !fields[o.field].Contains(x,y) || !known[k]) continue;
            if (k == 8) {  // contraseña de acceso: se envía enseguida, fuera del lote de Aplicar
                RemoteAccessEdit edit;
                if (editRemoteAccess(values[8] != 0, edit) && edit.change) {
                    kr_msg_settings m{};
                    m.op = KR_SETTINGS_ACCESS;
                    if (!edit.remove) strcpy_s(m.detail, edit.password);
                    waiting = send_settings(generation, m);
                    SecureZeroMemory(&m, sizeof m);
                    pendingSince = GetTickCount64();
                    message = waiting ? L"Guardando la contraseña de acceso…" : L"No se pudo enviar el pedido.";
                }
                return;
            }
            if (!o.editable) { message = L"Este ajuste solo puede cambiarse en el equipo asistido."; return; }
            message.clear();
            if (k == 17) editRemoteName(editName);
            else {
                const int next = (draft[k]+1)%5;
                draft[k] = groups[section].fields[o.field].values[next] ? next : 0;
            }
            return;
        }
    }
    void paint(HDC dc, REAL w, REAL h, REAL dpi, const std::wstring& label) {
        Graphics g(dc);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetTextRenderingHint(TextRenderingHintAntiAliasGridFit);
        g.Clear(rgb(0x040a16));
        if (w < 300 || h < 200) return;
        const REAL u = std::max(.58f, std::min({dpi, w/765.f, h/484.f}));
        const REAL margin = 20*u, total = std::min(w-2*margin, 1100*u), left = (w-total)/2;
        const REAL top = 78*u, step = std::min((h-top-12*u)/6, 54*u);
        const REAL menuWidth = std::min(total*.245f, 223*u);
        const REAL x = left + menuWidth + 18*u, width = left+total-x;
        auto text = [&](const std::wstring& t, RectF r, REAL size, uint32_t color, bool bold = false,
                        StringAlignment align = StringAlignmentNear) {
            texto(g,t,L"Segoe UI",bold ? FontStyleBold : FontStyleRegular,size*u,color,r,align,true);
        };
        LinearGradientBrush bg(RectF(0,0,w,h), rgb(0x061024), rgb(0x0b2039), LinearGradientModeForwardDiagonal);
        g.FillRectangle(&bg,0.f,0.f,w,h);
        back = RectF(left,16*u,116*u,40*u);
        botonMarca(g,back,L"Volver",IcoBack,false,false,14*u);
        text(L"Ajustes de " + label, RectF(left+134*u,9*u,total-134*u,52*u),19,kTexto,true);
        const Ico icons[] = {IcoAjustes,IcoCandado,IcoEquipo,IcoRecibir,IcoFavoritos,IcoInicio};
        for (int i = 0; i < 6; ++i) {
            const int group = remoteSections[i];
            auto& r = nav[group];
            r = RectF(left,top+i*step,menuWidth,step-4*u);
            if (section == group) tarjetaVidrio(g,r,11*u,accent(),true);
            dibujarIcono(g,icons[i],left+12*u,r.Y+r.Height/2-9*u,18*u,group == section ? accent() : kTenue);
            text(groups[group].name,RectF(left+40*u,r.Y,r.Width-42*u,r.Height),15,group == section ? kTexto : kTenue,true);
        }
        for (auto& field : fields) field = {};
        const REAL line = std::min(96*u,(h-top-124*u)/4);
        text(groups[section].name,RectF(x,top,width,38*u),21,kTexto,true);
        apply = discard = {};
        if (loaded) {
            for (int k = 1; k <= 18; ++k) {
                const RemoteOption o = k == 18 ? RemoteOption{About,1,true} : remoteOptions[k];
                if (o.section != section || (k != 18 && !known[k])) continue;
                const auto& f = groups[section].fields[o.field];
                auto& r = fields[o.field];
                r = RectF(x,top+45*u+o.field*line,width,line-7*u);
                tarjetaVidrio(g,r,13*u,(o.editable || k == 8) ? 0x487aaa : 0x355077);
                std::wstring value, desc = f.description;
                if (k == 2) value = draft[k] ? L"Instalado" : L"Portátil";
                else if (k == 8) { value = L"Cambiar"; desc = draft[k] ? L"Configurada · se guarda cifrada en el panel" : L"Sin configurar"; }
                else if (k == 17) { value = L"Cambiar"; desc = editName.empty() ? L"Nombre de Windows" : editName; }
                else if (k == 18) { value = L"Comprobar ahora"; desc = L"Consultar la versión publicada en el panel."; }
                else value = f.values[draft[k]];
                const bool editable = o.editable || k == 8;
                if (!editable) desc = L"Solo lectura · Se modifica en el equipo asistido";
                const bool toggle = o.editable && k != 8 && !wcscmp(f.values[0], L"No");
                const REAL a = toggle ? 62*u : std::min(194*u,width*.39f);
                const REAL available = width-a-40*u;
                text(f.caption,RectF(x+15*u,r.Y+r.Height*.06f,available,r.Height*.48f),15,kTexto,true);
                text(desc,RectF(x+15*u,r.Y+r.Height*.51f,available,r.Height*.40f),12,kTenue);
                RectF button(r.GetRight()-a-13*u,r.Y+r.Height*.2f,a,r.Height*.6f);
                if (toggle) drawSwitch(g,RectF(button.X+10*u,r.Y+r.Height/2-11*u,44*u,22*u),draft[k]!=0);
                else {
                    if (editable) tarjetaVidrio(g,button,9*u,accent());
                    text(value,button,13,editable ? accent() : kTenue,true,StringAlignmentCenter);
                }
            }
            if (section == About) text(L"Kairos Remote para Windows  ·  Versión " + version,
                RectF(x,top+48*u+2*line,width,46*u),16,kAcento,true,StringAlignmentCenter);
            if (dirty()) {
                apply = RectF(x+width-125*u,h-53*u,125*u,38*u);
                discard = RectF(apply.X-145*u,apply.Y,135*u,38*u);
                botonMarca(g,apply,L"Aplicar",IcoCheck,true,false,14*u,waiting);
                botonMarca(g,discard,L"Descartar",IcoCruz,false,false,14*u,waiting);
            }
        }
        text(message,RectF(x,h-81*u,width,26*u),13,kAcento);
    }
};
