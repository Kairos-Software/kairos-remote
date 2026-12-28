// Preferencias de la instalación. No se transmiten al panel.
struct Option {
    const wchar_t* key;
    const wchar_t* caption;
    const wchar_t* values[4];
    int value;
};
struct Group {
    const wchar_t* name;
    Option fields[4];
};
#define SWITCH(key, label) {L##key, L##label, {L"Desactivado", L"Activado"}, 0}
Group groups[] = {
    {L"General", {
        SWITCH("normal","Abrir en Ajustes"),
        SWITCH("silent","Silenciar avisos de sesión"),
        {L"language",L"Idioma de sesión",{L"Español",L"Português",L"English"},0}}},
    {L"Apariencia", {
        {L"accent",L"Color de acento",{L"Cian",L"Azul",L"Jade"},0},
        {L"size",L"Tamaño del ID",{L"Normal",L"Grande",L"Compacto"},0},
        SWITCH("simple","Fondo sin brillo")}},
    {L"Seguridad", {
        {L"configureAccess",L"Acceso sin confirmación",{L"Configurar"},0},
        {L"access",L"Permiso sugerido",{L"Solo ver",L"Ver y controlar"},0},
        SWITCH("confirm","Confirmación extra"), SWITCH("block","Rechazar solicitudes")}},
    {L"Privacidad", {
        SWITCH("hide","Ocultar ID en Inicio"), SWITCH("nocopy","Impedir copiar el ID"),
        SWITCH("history","Guardar recientes"), SWITCH("rotate","Renovar invitación")}},
    {L"Pantalla", {
        {L"res",L"Resolución",{L"Original",L"1920 × 1080",L"1280 × 720",L"1024 × 768"},0},
        {L"quality",L"Calidad",{L"Equilibrada",L"Alta",L"Ahorro"},0},
        {L"fps",L"Fotogramas por segundo",{L"30 FPS",L"15 FPS",L"60 FPS"},0},
        {L"fit",L"Escala",{L"Ajustar",L"Original"},0}}},
    {L"Audio", {SWITCH("sound","Sonido remoto"),SWITCH("mic","Micrófono"),SWITCH("alerts","Notificaciones")}},
    {L"Conexión", {{L"route",L"Ruta preferida",{L"Automática",L"Directa",L"Retransmisión"},0},
        SWITCH("adaptive","Calidad adaptativa")}},
    {L"Transferencias", {{L"dest",L"Destino",{L"Descargas",L"Documentos",L"Escritorio"},0},
        {L"ask",L"Recepción de archivos",{L"Preguntar",L"Rechazar"},0}}},
    {L"Actualizaciones", {{L"channel",L"Canal",{L"Estable",L"Piloto"},0}, SWITCH("updates","Buscar al iniciar")}},
    {L"Acerca de", {}}
};
#undef SWITCH
bool settingsOpen = false;
int selected = 0;
int focused = 0;
bool saveFailed = false;
RectF groupBox[10], fieldBox[4], backBox;
std::wstring preferences;

void loadPreferences() {
    preferences = g_config.carpeta + L"\\preferencias.ini";
    for (auto& group : groups) for (auto& field : group.fields) {
        if (!field.key || &field == &groups[2].fields[0]) continue;
        const UINT n = GetPrivateProfileIntW(L"Kairos", field.key, 0, preferences.c_str());
        field.value = n < 4 && field.values[n] ? static_cast<int>(n) : 0;
    }
}
void changePreference(int i) {
    if (selected == 2 && i == 0) {
        if (leer_sesion().rol != Rol::Ninguno) {
            MessageBoxW(g_principal, L"Finalizá la sesión antes de cambiar el acceso.", L"Seguridad", MB_OK);
            return;
        }
        saveFailed = DialogBoxParamW(GetModuleHandleW(nullptr), MAKEINTRESOURCEW(100), g_principal,
                                     accessDialog, leer_vista().codigo) == -1;
        return;
    }
    Option& field = groups[selected].fields[i];
    if (!field.key) return;
    int next = (field.value + 1) % 4;
    if (!field.values[next]) next = 0;
    saveFailed = !WritePrivateProfileStringW(L"Kairos", field.key, std::to_wstring(next).c_str(), preferences.c_str());
    if (!saveFailed) field.value = next;
}
uint32_t accent() {
    const uint32_t colors[] = {kAcento, 0x78afff, 0x54e5b8};
    return colors[groups[1].fields[0].value];
}
void paintPreferences(Graphics& g, REAL w, REAL h, REAL top, REAL s) {
    if (logo && logo->GetLastStatus() == Ok) {
        const REAL width = std::min(w * 0.41f, top * 2.5f);
        const REAL height = width * 240.0f / 984.0f;
        g.SetInterpolationMode(InterpolationModeHighQualityBicubic);
        g.DrawImage(logo, RectF(w-width-16, (top-height)/2, width, height));
    }
    const bool narrow = w < 620;
    const REAL pad = narrow ? 9.0f : 20.0f*s;
    const REAL textSize = std::max(12.0f, std::min(15.f,14.0f*s));
    const REAL tabWidth = narrow ? (w-3*pad)/2 : std::min(212.f,std::max(162.f,w*0.20f));
    const REAL tabHeight = narrow ? std::min(40.0f,(h-top)*0.38f/5) : std::min(45.f,(h-top-2*pad)/10);
    auto box = [&](RectF r, uint32_t color, bool active) {
        GraphicsPath path;
        redondeado(path,r.X,r.Y,r.Width,r.Height,std::min(10.0f,r.Height/3));
        SolidBrush fill(rgb(color));
        Pen border(rgb(active ? accent() : kLinea),1.0f);
        g.FillPath(&fill,&path);
        g.DrawPath(&border,&path);
    };
    auto label = [&](const wchar_t* t,RectF r, uint32_t color, bool bold) {
        const INT style = bold ? FontStyleBold : FontStyleRegular;
        texto(g,t,L"Segoe UI",style,ajustar(g,t,L"Segoe UI",style,textSize,r.Width),color,r,StringAlignmentCenter);
    };
    backBox = RectF(pad, (top-34)/2, 116, 34);
    box(backBox,0x10344d,false);
    label(L"‹ Inicio · Esc",backBox,accent(),true);
    for(int i=0;i<10;++i){
        RectF r(pad+(narrow && i%2 ? tabWidth+pad : 0),top+pad+tabHeight*static_cast<REAL>(narrow?i/2:i),
                tabWidth,tabHeight-3);
        groupBox[i]=r;
        if(i==selected)box(r,0x10344d,true);
        label(groups[i].name,r,i==selected?accent():kTenue,i==selected);
    }
    const REAL x = narrow ? pad : 2*pad+tabWidth, y = top+pad+(narrow?5*tabHeight:0);
    const REAL width = std::min(900.f,w-x-pad), height = std::min(426.f,h-y-pad);
    box(RectF(x,y,width,height),kTarjeta,false);
    const REAL line = height/6;
    const std::wstring title=std::wstring(L"Ajustes   /   ")+groups[selected].name;
    label(title.c_str(),RectF(x,y,width,line),accent(),true);
    for(int i=0;i<4;++i){
        fieldBox[i]=RectF();
        const Option& f=groups[selected].fields[i];
        if(!f.key)continue;
        RectF r(x+pad,y+line*static_cast<REAL>(i+1),width-2*pad,line-4);
        fieldBox[i]=r;
        box(r,0x112941,focused==i);
        const bool live=(selected==2 && i==0) || selected==1 || (selected==0 && i==0) || (selected==3 && i<2);
        const REAL offset=narrow?6.f:16.f;
        const REAL cap=r.Width*.60f-offset;
        const REAL first=r.Height>43?r.Height*.62f:r.Height;
        texto(g,f.caption,L"Segoe UI",0,ajustar(g,f.caption,L"Segoe UI",0,textSize,cap),kTexto,
              RectF(r.X+offset,r.Y,cap,first),StringAlignmentNear);
        if(first<r.Height)texto(g,live?(selected==0?L"Al reiniciar":L"Aplicación inmediata"):L"Solo preferencia · en desarrollo",
            L"Segoe UI",0,narrow?9.f:12.f,live?accent():kTenue,RectF(r.X+offset,r.Y+first-4,cap,r.Height-first),StringAlignmentNear);
        if (wcscmp(f.values[0], L"Desactivado")==0) {
            const REAL size = std::min(r.Height * 0.55f, std::max(16.0f, 18.0f*s));
            const REAL left = r.X+r.Width-2*size-offset, topSwitch = r.Y+(r.Height-size)/2;
            box(RectF(left,topSwitch,2*size,size), f.value ? accent() : 0x354967, false);
            SolidBrush thumb(rgb(f.value ? kFondo : kTexto));
            g.FillEllipse(&thumb,left+(f.value?size:0)+3,topSwitch+3,size-6,size-6);
        } else {
            const std::wstring value=std::wstring(f.values[f.value])+L"    ›";
            label(value.c_str(),RectF(r.X+r.Width*.61f,r.Y,r.Width*.38f,r.Height),accent(),true);
        }
    }
    if(selected==9){
        label(L"Kairos Remote · Windows",RectF(x,y+line,width,line),kTexto,true);
        const std::string version = kr_version();
        const std::wstring caption = L"Versión " + std::wstring(version.begin(), version.end());
        label(caption.c_str(),RectF(x,y+2*line,width,line),kTenue,false);
        label(L"Grupo Kairos",RectF(x,y+3*line,width,line),accent(),true);
    }
    const wchar_t* hint = selected==1 ? L"Clic para cambiar · Guardado local automático" :
        L"Clic para cambiar · Se guarda para futuras versiones";
    if(selected==0)hint=L"Clic para cambiar · Guardado automático en esta PC";
    if(selected==2)hint=L"Configurá la contraseña de acceso para este ID";
    if(selected==3)hint=L"Solo los controles del ID están activos";
    if(selected==9)hint=L"Configuración guardada en este dispositivo";
    label(saveFailed?L"No se pudo guardar el ajuste":hint,RectF(x+pad,y+5*line,width-2*pad,line),
          saveFailed?0xff9090:kTenue,false);
}
