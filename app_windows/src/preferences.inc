// Solo se exponen opciones con efecto en esta versión.
struct Option {
    const wchar_t* key;
    const wchar_t* caption;
    const wchar_t* description;
    const wchar_t* values[4];
    int value;
};
struct Group { const wchar_t* name; Option fields[4]; };
enum Section { General, Appearance, Security, Privacy, Display, Account, About, SectionCount };
constexpr int sectionOrder[] = {General, Account, Security, Display, Privacy, Appearance, About};
#define SWITCH(key, label, help) {L##key, L##label, L##help, {L"No", L"Sí"}, 0}
Group groups[] = {
    {L"General", {
        SWITCH("startup", "Iniciar con Windows", "Abrir en la bandeja al iniciar sesión."),
        {L"install", L"Instalación", L"Solo para este usuario, sin permisos de administrador.", {L"Instalar en este equipo"}, 0},
        SWITCH("normal", "Abrir en Ajustes", "Mostrar esta sección al abrir la aplicación.")}},
    {L"Apariencia", {
        {L"accent", L"Color de acento", L"Controles y selección del menú.", {L"Cian", L"Azul", L"Jade"}, 0},
        {L"size", L"Tamaño del ID", L"Cifras de Recibir asistencia.", {L"Normal", L"Grande", L"Compacto"}, 0},
        SWITCH("simple", "Fondo sin brillo", "Reducir los efectos de luz.")}},
    {L"Seguridad", {
        SWITCH("accept", "Aceptar solicitudes", "Al apagarlo, también se bloquea el acceso con contraseña."),
        {L"configureAccess", L"Acceso sin confirmación", L"Definí una contraseña exclusiva para este equipo.", {L"Configurar"}, 0},
        {L"access", L"Permiso sugerido", L"Resalta una opción al recibir una solicitud.", {L"Solo ver", L"Ver y controlar"}, 0}}},
    {L"Privacidad", {
        SWITCH("hide", "Ocultar ID en Inicio", "Reemplazar las cifras por puntos."),
        SWITCH("nocopy", "Impedir copiar el ID", "Desactivar el botón y el atajo Ctrl+C de Inicio.")}},
    {L"Pantalla", {
        {L"quality", L"Calidad", L"Tasa de video al compartir esta pantalla.", {L"Equilibrada · 4 Mbps", L"Alta · 8 Mbps", L"Ahorro · 1,8 Mbps"}, 0},
        {L"captureFps", L"Cuadros por segundo", L"Máximo al compartir. Las imágenes repetidas se omiten.", {L"30 FPS", L"20 FPS", L"15 FPS", L"60 FPS"}, 0}}},
    {L"Cuenta", {{L"account", L"Cuenta del panel", L"Vinculá este equipo con tu usuario.", {L"Iniciar sesión"}, 0}}},
    {L"Acerca de", {}}
};
#undef SWITCH
bool settingsOpen = false;
int selected = General, focused = 0;
RectF groupBox[SectionCount], fieldBox[4], backBox;
std::wstring preferences, settingsMessage;
bool isInstalled = false;

SessionOptions sessionOptions() {
    // El orden guarda compatibilidad con los Ajustes ya guardados (0 = 30 FPS); 60 FPS desde la entrada 044.
    constexpr uint32_t fps[] = {30, 20, 15, 60}, kbps[] = {4000, 8000, 1800};
    return {groups[Security].fields[0].value != 0, fps[groups[Display].fields[1].value],
            kbps[groups[Display].fields[0].value]};
}

void loadPreferences() {
    preferences = g_config.carpeta + L"\\preferencias.ini";
    for (auto& group : groups) for (auto& field : group.fields) {
        if (!field.key || !field.values[1]) continue;
        const int fallback = &field == &groups[Security].fields[0] ?
            !GetPrivateProfileIntW(L"Kairos", L"block", 0, preferences.c_str()) : 0;
        const UINT n = GetPrivateProfileIntW(L"Kairos", field.key, fallback, preferences.c_str());
        field.value = n < 4 && field.values[n] ? static_cast<int>(n) : fallback;
    }
    groups[General].fields[0].value = installation::startup();
    isInstalled = installation::installed() && !installation::outdated();  // más vieja: se ofrece actualizar
    g_sesiones.options = sessionOptions();
}

void changePreference(int i) {
    Option& field = groups[selected].fields[i];
    if (!field.key) return;
    settingsMessage.clear();
    if (selected == General && i < 2) {
        if (!profileIntegration) settingsMessage = L"Disponible al abrir la aplicación sin opciones de prueba.";
        else if (i == 0) {
            if (installation::set_startup(!field.value)) field.value = installation::startup();
            else settingsMessage = L"No se pudo actualizar el inicio con Windows.";
        } else if (!isInstalled) {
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
    if (selected == Account) {
        const Vista v = leer_vista();
        if (v.accountBusy) return;
        if (v.estado != Estado::EnLinea || !g_config.url.https) settingsMessage = L"Se necesita una conexión segura con el panel.";
        else if (v.account.empty()) showDialog(DialogMode::Account);
        else if (!change_account(nullptr, nullptr)) settingsMessage = L"No se pudo cerrar la sesión.";
        return;
    }
    int next = (field.value + 1) % 4;
    if (!field.values[next]) next = 0;
    if (!WritePrivateProfileStringW(L"Kairos", field.key, std::to_wstring(next).c_str(), preferences.c_str())) {
        settingsMessage = L"No se pudo guardar el ajuste.";
        return;
    }
    field.value = next;
    update_session_options(sessionOptions());
}
uint32_t accent() {
    const uint32_t colors[] = {kAcento, 0x78afff, 0x54e5b8};
    return colors[groups[Appearance].fields[0].value];
}
