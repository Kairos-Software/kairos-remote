#include "destination.h"
RectF menu[4], requestBox, entryBox, recentBox;
std::wstring target, feedback;
int page=0;
bool editing=false;

void paintHome(Graphics& g, REAL w, REAL h, REAL top, const Vista& v, const Presentacion& p) {
    const bool narrow=w<760;
    const REAL side=narrow?48:std::min(w*.19f,202.f);
    const REAL pad=std::min(w*.022f,30.f);
    const REAL x=side+pad, width=w-side-pad*2;
    const REAL gap=std::min(22.f,pad), y=top+pad;
    const REAL remaining=h-y-40;
    const REAL cw=narrow?width:(width-gap)/2;
    const REAL ch=std::min(282.f,remaining*(narrow?.39f:.69f));
    const REAL scale=std::min(1.f,std::min(cw/340,ch/265));
    const REAL inset=cw*.065f;
    const REAL right=narrow?x:x+cw+gap, second=narrow?y+ch+8:y;
    const auto a=accent();
    auto box=[&](RectF r,uint32_t fill,uint32_t edge){
        GraphicsPath path;
        redondeado(path,r.X,r.Y,r.Width,r.Height,std::min(15.f,r.Height*.24f));
        SolidBrush brush(rgb(fill)); Pen pen(rgb(edge));
        g.FillPath(&brush,&path); g.DrawPath(&pen,&path);
    };
    auto label=[&](RectF r,const std::wstring& t,REAL size,uint32_t color,bool bold=false,bool center=false){
        int style=bold?FontStyleBold:FontStyleRegular;
        texto(g,t,L"Segoe UI",style,ajustar(g,t,L"Segoe UI",style,size,r.Width),color,r,
              center?StringAlignmentCenter:StringAlignmentNear);
    };
    SolidBrush bg(rgb(kBarra)); g.FillRectangle(&bg,0.f,top,side,h-top);
    const wchar_t* names[]={L"Inicio",L"Recientes",L"Favoritos",L"Ajustes"};
    const wchar_t* icons[]={L"⌂",L"◷",L"☆",L"⚙"};
    for(int i=0;i<4;i++){
        REAL yy=y+i*std::min(48.f,remaining/5);
        menu[i]=RectF(6,yy,side-12,44);
        if(i==page)box(menu[i],0x10334b,0x19435b);
        texto(g,icons[i],L"Segoe UI Symbol",0,20,i==page?a:kTenue,RectF(6,yy,36,44),StringAlignmentCenter);
        if(!narrow)label(RectF(46,yy,side-54,44),names[i],16,i==page?a:kTexto,i==page);
    }
    boton=requestBox=entryBox=recentBox=RectF();
    if(page){
        label(RectF(x,y,width,52),names[page],26,kTexto,true);
        label(RectF(x,y+54,width,60),page==1?L"Todavía no hay sesiones.":L"Todavía no hay favoritos.",16,kTenue);
        return;
    }
    box(RectF(x,y,cw,ch),0x102943,0x215470);
    box(RectF(right,second,cw,ch),kTarjeta,kLinea);
    const REAL inner=cw-inset*2, left=x+inset, rx=right+inset;
    const REAL body=std::max(11.f,15*scale);
    for(int i=0;i<2;i++){
        REAL l=i?rx:left,t=i?second:y;
        REAL icon=std::min(42.f,ch*.15f);
        box(RectF(l,t+ch*.09f,icon,icon),0x103d52,0x195069);
        label(RectF(l,t+ch*.09f,icon,icon),i?L"↑":L"↓",icon*.65f,a,true,true);
        label(RectF(l+icon+10,t+ch*.06f,inner-icon-10,ch*.21f),i?L"Dar asistencia":L"Recibir asistencia",std::max(14.f,19*scale),kTexto,true);
        if(ch>190)label(RectF(l,t+ch*.27f,inner,ch*.15f),i?L"Ingresá el ID del equipo remoto.":L"Compartí tu ID con el técnico.",body,kTenue);
    }
    const REAL offset=ch>190?.44f:.30f;
    label(RectF(left,y+ch*offset,inner,ch*.12f),L"TU ID DE CONEXIÓN",body*.85f,a,true);
    auto code=groups[3].fields[0].value?std::wstring(L"••• ••• •••"):formatear_codigo(v.codigo);
    label(RectF(left,y+ch*(offset+.11f),inner,ch*.22f),code,std::min(ch*.18f,scale*(groups[1].fields[1].value==2?27.f:groups[1].fields[1].value?40.f:34.f)),kTexto,true);
    boton=RectF(left,y+ch*.79f,inner,ch*.15f);
    box(boton,0x12394f,0x215470);
    label(boton,groups[3].fields[1].value?L"Copia desactivada":copiado?L"ID copiado":L"Copiar ID",body,a,true,true);
    entryBox=RectF(rx,second+ch*offset,inner,ch*.17f);
    box(entryBox,kFondo,editing?a:kLinea);
    std::wstring display=target;
    if(display.size()>6)display.insert(6,L" ");
    if(display.size()>3)display.insert(3,L" ");
    label(entryBox,target.empty()&&!editing?L"ID del equipo":display+(editing?L" |":L""),body+2,kTexto,false,true);
    requestBox=RectF(rx,second+ch*(offset+.21f),inner,ch*.17f);
    box(requestBox,a,a);
    label(requestBox,L"Solicitar acceso   →",body,kFondo,true,true);
    label(RectF(rx,second+ch*.83f,inner,ch*.16f),feedback,body*.86f,kTexto,false,true);
    REAL below=second+ch+5, space=std::min(112.f,h-36-below);
    recentBox=RectF(x,below,width,space);
    label(RectF(x,below,width,space*.45f),L"Equipos recientes",body,kTexto,true);
    RectF row(x,below+space*.45f,width,space*.51f);
    box(row,kTarjeta,kLinea);
    label(RectF(x+12,row.Y,width-24,row.Height),L"Sin sesiones recientes   ·   Ver historial  →",body,kTenue);
    label(RectF(x,h-34,width,32),p.detalle,13,kTenue);
}

void validateTarget(){
    editing=true;
    const auto status=checkDestination(target,leer_vista().codigo);
    if(status==Destination::invalid)feedback=L"Ingresá un ID válido de nueve cifras.";
    else if(status==Destination::self)feedback=L"Es el ID de este equipo.";
    else feedback=L"Sesiones remotas aún no disponibles.";
}
