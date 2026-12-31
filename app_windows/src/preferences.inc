// Solo se exponen opciones con efecto en esta versión.
struct Option {
    const wchar_t* key;
    const wchar_t* caption;
    const wchar_t* description;
    const wchar_t* values[5];
    int value;
    int draft = 0;
};
struct Group { const wchar_t* name; Option fields[4]; };
enum Section { General, Appearance, Security, Privacy, Display, Account, About, SectionCount };
constexpr int sectionOrder[] = {General, Account, Security, Display, Privacy, Appearance, About};
#define SWITCH(key, label, help) {L##key, L##label, L##help, {L"No", L"Sí"}, 0}
Group groups[] = {
    {L"General", {
        // wWinMain consulta el primer valor de General al abrir la aplicación.
        SWITCH("normal", "Abrir en Ajustes", "Mostrar esta sección al abrir la aplicación."),
        {L"install", L"Instalación", L"Solo para este usuario, sin permisos de administrador.", {L"Instalar en este equipo"}, 0},
        SWITCH("startup", "Iniciar con Windows", "Abrir en la bandeja al iniciar sesión."),
        {L"nombre", L"Nombre de este equipo", L"Visible en el panel y al conectarte.", {L"Cambiar"}, 0}}},
    {L"Apariencia", {
        {L"accent", L"Color de acento", L"Controles y selección del menú.", {L"Cian", L"Azul", L"Jade"}, 0},
        {L"size", L"Tamaño del ID", L"Cifras de Recibir asistencia.", {L"Normal", L"Grande", L"Compacto"}, 0},
        SWITCH("simple", "Fondo sin brillo", "Reducir los efectos de luz.")}},
    {L"Seguridad", {
        SWITCH("accept", "Aceptar solicitudes", "Al apagarlo, también se bloquea el acceso con contraseña."),
        {L"configureAccess", L"Acceso sin confirmación", L"Definí una contraseña exclusiva para este equipo.", {L"Configurar"}, 0},
        {L"access", L"Permiso sugerido", L"Resalta una opción al recibir una solicitud.", {L"Solo ver", L"Ver y controlar"}, 0},
        // Entrada 050: como AnyDesk o TeamViewer, cerrar la ventana no desconecta el equipo.
        SWITCH("closeToTray", "Seguir disponible al cerrar", "La X oculta la ventana en la bandeja.")}},
    {L"Privacidad", {
        SWITCH("hide", "Ocultar ID en Inicio", "Reemplazar las cifras por puntos."),
        SWITCH("nocopy", "Impedir copiar el ID", "Desactivar el botón y el atajo Ctrl+C de Inicio."),
        SWITCH("privacyMode", "Permitir modo privacidad", "El técnico con control puede ocultar la pantalla y bloquear la entrada local."),
        // Entrada 055: nombre que ven en el chat; puede ser distinto del nombre del equipo.
        {L"chatName", L"Nombre en el chat", L"Cómo te ven al chatear.", {L"Cambiar"}, 0}}},
    {L"Pantalla", {
        {L"quality", L"Calidad", L"Tasa de video al compartir esta pantalla.", {L"Equilibrada · 8 Mbps", L"Alta · 14 Mbps", L"Ahorro · 3 Mbps"}, 0},
        {L"captureFps", L"Cuadros por segundo", L"Máximo al compartir. Las imágenes repetidas se omiten.", {L"30 FPS", L"20 FPS", L"15 FPS", L"60 FPS", L"Automático · hasta 60"}, 0}}},
    {L"Cuenta", {{L"account", L"Cuenta del panel", L"Iniciá sesión para ver Mis equipos.", {L"Iniciar sesión"}, 0}}},
    // Entrada 047: actualizaciones. Por omisión se instalan solas cuando no hay una sesión.
    {L"Acerca de", {
        SWITCH("manualUpdate", "Solo actualizar a mano", "Al apagarlo, las versiones nuevas se instalan solas."),
        {L"checkUpdate", L"Buscar actualizaciones", L"Consulta el panel e instala la versión nueva si hay.", {L"Comprobar ahora"}, 0}}}
};
#undef SWITCH
bool settingsOpen = false;
int selected = General, focused = 0;
constexpr int startupField = 2, nameField = 3, applyFocus = 4, discardFocus = 5;
constexpr int privacyModeField = 2;  // en Privacidad
constexpr int chatNameField = 3;     // en Privacidad (055)
constexpr int closeToTrayField = 3;  // en Seguridad
RectF groupBox[SectionCount], fieldBox[4], backBox, applyBox, discardBox;
std::wstring preferences, settingsMessage, savedName, draftName, systemName, savedChatName, draftChatName;
bool isInstalled = false;
enum class SettingsPrompt { None, Name, Leave };
INT_PTR showSettingsPrompt(SettingsPrompt prompt);
bool editChatName();

bool pendingPreferences() {
    if (draftName != savedName || draftChatName != savedChatName) return true;
    for (const auto& group : groups) for (const auto& field : group.fields)
        if (field.draft != field.value) return true;
    return false;
}

void discardPreferences() {
    for (auto& group : groups) for (auto& field : group.fields) field.draft = field.value;
    draftName = savedName;
    draftChatName = savedChatName;
    settingsMessage.clear();
    if (focused >= applyFocus) focused = 0;
}

SessionOptions sessionOptions(int Option::*source = &Option::value) {
    // El orden guarda compatibilidad con los Ajustes ya guardados (0 = 30 FPS); 60 FPS desde la entrada 044.
    constexpr uint32_t fps[] = {30, 20, 15, 60, 60}, kbps[] = {8000, 14000, 3000};  // entrada 045: más tasa, texto nítido
    return {groups[Security].fields[0].*source != 0, fps[groups[Display].fields[1].*source],
            kbps[groups[Display].fields[0].*source], groups[Display].fields[1].*source == 4,
            groups[Privacy].fields[privacyModeField].*source != 0};
}

// Entrada 055: el nombre del chat, o el del equipo si no se eligió otro.
std::wstring chatDisplayName() {
    if (!savedChatName.empty()) return savedChatName;
    if (!savedName.empty()) return savedName;
    return systemName.empty() ? windowsDeviceName() : systemName;
}
void publishChatName() { set_chat_name(utf8(chatDisplayName())); }

void loadPreferences() {
    preferences = g_config.carpeta + L"\\preferencias.ini";
    for (auto& group : groups) for (auto& field : group.fields) {
        if (!field.key || !field.values[1]) continue;
        const int fallback = &field == &groups[Security].fields[0] ?
            !GetPrivateProfileIntW(L"Kairos", L"block", 0, preferences.c_str()) :
            (&field == &groups[Security].fields[closeToTrayField] ||
             &field == &groups[Privacy].fields[privacyModeField]) ? 1 : 0;
        const UINT n = GetPrivateProfileIntW(L"Kairos", field.key, fallback, preferences.c_str());
        field.value = n < 5 && field.values[n] ? static_cast<int>(n) : fallback;
    }
    groups[General].fields[startupField].value = installation::startup();
    wchar_t name[131]{};
    GetPrivateProfileStringW(L"Kairos", L"nombre", L"", name, 131, preferences.c_str());
    savedName = name;
    if (!normalizeDeviceName(savedName)) savedName.clear();
    setDeviceName(savedName);
    systemName = windowsDeviceName();
    GetPrivateProfileStringW(L"Kairos", L"nombreChat", L"", name, 131, preferences.c_str());
    savedChatName = name;
    if (!normalizeDeviceName(savedChatName)) savedChatName.clear();
    discardPreferences();
    publishChatName();
    isInstalled = installation::installed() && !installation::outdated();  // más vieja: se ofrece actualizar
    g_sesiones.options = sessionOptions();
    set_auto_update(groups[About].fields[0].value == 0);
}

// Las API de perfil escriben en ANSI salvo que el archivo ya tenga BOM UTF-16.
// Se prepara una copia en el mismo directorio, conservando las claves ajenas a Ajustes.
bool stagePreferences(const wchar_t* path, bool& existing) {
    std::wstring data(1, L'\xfeff');
    HANDLE file = CreateFileW(preferences.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    existing = file != INVALID_HANDLE_VALUE;
    if (!existing && GetLastError() != ERROR_FILE_NOT_FOUND) return false;
    if (existing) {
        LARGE_INTEGER size{};
        if (!GetFileSizeEx(file, &size) || size.QuadPart > 1024 * 1024) { CloseHandle(file); return false; }
        std::string bytes(size.LowPart, '\0');
        DWORD read = 0;
        const bool ok = !size.LowPart || (ReadFile(file, &bytes[0], size.LowPart, &read, nullptr) && read == size.LowPart);
        CloseHandle(file);
        if (!ok) return false;
        if (bytes.compare(0, 2, "\xff\xfe") == 0) {
            if (read % 2) return false;
            data.resize(read / 2);
            std::memcpy(&data[0], bytes.data(), read);
        } else if (read) {
            data.resize(read + 1);
            const int n = MultiByteToWideChar(CP_ACP, 0, bytes.data(), static_cast<int>(read), &data[1], static_cast<int>(read));
            if (!n) return false;
            data.resize(n + 1);
        }
    }
    file = CreateFileW(path, GENERIC_WRITE, 0, nullptr, TRUNCATE_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) return false;
    DWORD written = 0;
    const DWORD length = static_cast<DWORD>(data.size() * sizeof(wchar_t));
    const bool ok = WriteFile(file, data.data(), length, &written, nullptr) && written == length;
    CloseHandle(file);
    if (!ok) return false;
    for (const auto& group : groups) for (const auto& field : group.fields) {
        if (field.key && field.values[1] &&
            !WritePrivateProfileStringW(L"Kairos", field.key, std::to_wstring(field.draft).c_str(), path)) return false;
    }
    // Las comillas exteriores preservan espacios y comillas del propio nombre.
    const auto quoted = L"\"" + draftName + L"\"";
    if (!WritePrivateProfileStringW(L"Kairos", L"nombre", quoted.c_str(), path)) return false;
    wchar_t check[131]{};
    GetPrivateProfileStringW(L"Kairos", L"nombre", L"", check, 131, path);
    if (draftName != check) return false;
    const auto chatQuoted = L"\"" + draftChatName + L"\"";
    if (!WritePrivateProfileStringW(L"Kairos", L"nombreChat", chatQuoted.c_str(), path)) return false;
    GetPrivateProfileStringW(L"Kairos", L"nombreChat", L"", check, 131, path);
    return draftChatName == check;
}

bool applyPreferences(bool (*update)(SessionOptions) = update_session_options) {
    if (!pendingPreferences()) return true;
    auto& startup = groups[General].fields[startupField];
    const bool changeStartup = startup.value != startup.draft;
    if (changeStartup && !profileIntegration) {
        settingsMessage = L"El inicio con Windows no está disponible en modo de prueba.";
        return false;
    }
    wchar_t temp[MAX_PATH]{};
    settingsMessage = L"No se pudieron guardar los ajustes.";
    if (g_config.carpeta.empty() || !GetTempFileNameW(g_config.carpeta.c_str(), L"krp", 0, temp)) return false;
    bool existing = false;
    if (!stagePreferences(temp, existing)) { DeleteFileW(temp); return false; }
    const std::wstring backup = std::wstring(temp) + L".bak";
    if (changeStartup && !installation::set_startup(startup.draft != 0)) {
        DeleteFileW(temp);
        settingsMessage = L"No se pudo actualizar el inicio con Windows.";
        return false;
    }
    const bool saved = existing ? ReplaceFileW(preferences.c_str(), temp, backup.c_str(), 0, nullptr, nullptr) != 0
                                : MoveFileExW(temp, preferences.c_str(), MOVEFILE_WRITE_THROUGH) != 0;
    if (saved) {
        const auto options = sessionOptions(&Option::draft);
        if (update(options)) {
            if (existing) DeleteFileW(backup.c_str());
            for (auto& group : groups) for (auto& field : group.fields) field.value = field.draft;
            savedName = draftName;
            savedChatName = draftChatName;
            setDeviceName(savedName);
            publishChatName();
            g_sesiones.options = options;
            set_auto_update(groups[About].fields[0].value == 0);
            if (focused >= applyFocus) focused = 0;
            settingsMessage = L"Cambios guardados";
            return true;
        }
        settingsMessage = L"No se pudieron aplicar las opciones de sesión.";
        if (!(existing ? MoveFileExW(backup.c_str(), preferences.c_str(), MOVEFILE_REPLACE_EXISTING)
                       : DeleteFileW(preferences.c_str())))
            settingsMessage = L"No se pudieron restaurar los ajustes anteriores.";
    } else {
        // ReplaceFile puede haber movido el original al respaldo antes de fallar.
        if (existing && GetLastError() == ERROR_UNABLE_TO_MOVE_REPLACEMENT_2 &&
            !MoveFileW(backup.c_str(), preferences.c_str()))
            settingsMessage = L"No se pudieron restaurar los ajustes anteriores.";
        DeleteFileW(temp);
    }
    if (changeStartup && !installation::set_startup(startup.value != 0))
        settingsMessage = L"No se pudo restaurar el inicio con Windows.";
    return false;
}

bool confirmPreferences() {
    if (!pendingPreferences()) return true;
    const INT_PTR result = showSettingsPrompt(SettingsPrompt::Leave);
    if (result == IDOK) return applyPreferences();
    if (result != IDNO) return false;
    discardPreferences();
    return true;
}

void changeOwnDevice(HWND window);

void changePreference(int i) {
    if (i == applyFocus) { applyPreferences(); return; }
    if (i == discardFocus) { discardPreferences(); return; }
    if (i < 0 || i >= 4) return;
    if (selected == Account && i == 1) {
        if (fieldBox[1].Width > 0) changeOwnDevice(g_principal);
        return;
    }
    Option& field = groups[selected].fields[i];
    if (!field.key) return;
    settingsMessage.clear();
    if (selected == Privacy && i == chatNameField) {
        editChatName();
        return;
    }
    if (selected == General && i == nameField) {
        showSettingsPrompt(SettingsPrompt::Name);
        return;
    }
    if (selected == General && i == 1) {
        if (!profileIntegration) settingsMessage = L"Disponible al abrir la aplicación sin opciones de prueba.";
        else if (!isInstalled) {
            isInstalled = installation::install();
            settingsMessage = isInstalled ? L"Instalado" : L"No se pudo completar la instalación.";
        }
        return;
    }
    if (selected == Security && i == 1) {
        if (leer_sesion().rol != Rol::Ninguno) settingsMessage = L"Finalizá la sesión antes de cambiar el acceso.";
        else showDialog(DialogMode::Access);
        return;
    }
    if (selected == About && i == 1) {
        if (leer_vista().updateBusy) return;
        if (!check_update(true)) settingsMessage = L"Se necesita una conexión segura con el panel.";
        return;
    }
    if (selected == Account) {
        const Vista v = leer_vista();
        if (v.accountBusy) return;
        if (v.estado != Estado::EnLinea || !g_config.url.https) settingsMessage = L"Se necesita una conexión segura con el panel.";
        else if (v.account.empty()) showDialog(DialogMode::Account);
        else if (!change_account(nullptr, nullptr)) settingsMessage = L"No se pudo cerrar la sesión.";
        return;
    }
    const int next = (field.draft + 1) % 5;
    field.draft = field.values[next] ? next : 0;
}
uint32_t accent() {
    const uint32_t colors[] = {kAcento, 0x78afff, 0x54e5b8};
    return colors[groups[Appearance].fields[0].value];
}
