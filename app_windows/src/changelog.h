#pragma once

// Hora de Argentina. Agregar cada publicación al principio y actualizar marca.rc.
struct ReleaseEntry {
    const wchar_t* version;
    const wchar_t* published;
    const wchar_t* summary;
};

constexpr ReleaseEntry kChangelog[] = {
    {L"0.8.5", L"01/01/2027 04:15", L"Copiar y pegar archivos directo con Ctrl+C y Ctrl+V o arrastrando al visor, en los dos "
        L"sentidos. Confirmaciones con el diseño de Kairos. La contraseña con la que entrás queda guardada en el panel."},
    {L"0.8.4", L"31/12/2026 22:05", L"Conectar desde el chat usa la contraseña escrita, la pide si el equipo tiene una o espera "
        L"a que el cliente acepte. El chat se acopla a la pestaña de la conexión."},
    {L"0.8.3", L"31/12/2026 20:00", L"Chat previo sin conexión corregido. Chat más compacto, oscuro y anclado a la pestaña de cada equipo. "
        L"Registro de la asistencia renovado. La contraseña con la que te conectás queda guardada en el panel."},
    {L"0.8.2", L"31/12/2026 18:00", L"Gestor de archivos de dos paneles. Ajustes del equipo remoto desde la sesión. "
        L"Chat nuevo y chat antes de conectar, con aviso cada 5 minutos. Nombre en el chat con marca de verificado."},
    {L"0.8.1", L"31/12/2026 15:30", L"Serie, número de parte, Office e inicio con Windows en el panel. "
        L"La contraseña de acceso se guarda en el panel. Buscar actualizaciones desde la bandeja. Historial de versiones."},
    {L"0.8.0", L"31/12/2026 12:03", L"Varias conexiones a la vez y pestañas dentro de la ventana principal."},
    {L"0.7.0", L"30/12/2026 01:25", L"Varios monitores, modo privacidad, bloquear y cerrar la sesión de Windows."},
    {L"0.6.0", L"29/12/2026 23:45", L"Transferir archivos, chat en la sesión y nota al terminar."},
    {L"0.5.8", L"29/12/2026 22:15", L"Cerrar sesión desde Mis equipos."},
    {L"0.5.7", L"29/12/2026 21:46", L"Sigue disponible en la bandeja al cerrar la ventana."},
    {L"0.5.6", L"29/12/2026 16:50", L"Imagen más nítida y fluida. Agregar este equipo a mi cuenta."},
    {L"0.5.5", L"29/12/2026 14:21", L"Actualización automática y FPS automáticos."},
    {L"0.5.4", L"29/12/2026 13:27", L"Resolución que se adapta a la red."},
    {L"0.5.3", L"29/12/2026 12:49", L"Mis equipos por usuario, agregar por ID y pantalla completa."},
    {L"0.5.2", L"29/12/2026 11:17", L"Imagen nítida, 60 FPS, escribir y pegar el ID."},
    {L"0.5.1", L"29/12/2026 08:55", L"Actualizar la copia instalada, Mis equipos y batería."},
    {L"0.5.0", L"29/12/2026 07:22", L"Fluidez: acuse de video, puntero aparte y tasa adaptable."},
    {L"0.4.0", L"29/12/2026 00:52", L"Portapapeles, nuevo diseño, cuenta y .exe portátil."},
};
