#pragma once
#include "confirm175.h"
#include "face.h"
#include "letters.h"
#include "voice.h"

enum card175 {
    CARD_NONE, CARD_LOADING, CARD_DAY, CARD_DISABLED, CARD_NETWORK,
    CARD_CONFIRM, CARD_DEMO_OK, CARD_CANCEL, CARD_ERASED, CARD_STORAGE,
    CARD_MIC_ON, CARD_MIC_OFF, CARD_USB, CARD_AUTH, CARD_DONE, CARD_DRAFT, CARD_LONG, CARD_PAIR_FIRST, CARD_RESULT, CARD_WASH, CARD_UNCERTAIN, CARD_RETRAIN
};
typedef struct { enum card175 kind; enum confirm175 what; voice_day_t day; uint8_t scope; char text[109]; const char *title; } card175_t;

static inline void digit175(uint16_t *p,int left,int y,unsigned d,int k,uint16_t color) {
    static const uint8_t glyphs[10][5]={
      {62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},
      {24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},
      {54,73,73,73,54},{6,73,73,41,30}
    };
    if(d>9) return;
    for(int x=0;x<5;x++) for(int row=0;row<7;row++) if(glyphs[d][x]&(1<<row))
        for(int j=0;j<k;j++) for(int i=0;i<k;i++)
            p[(y+row*k+j)*480+left+x*k+i]=color;
}
static inline void number175(uint16_t *p,int cx,int y,unsigned n,int k,uint16_t color) {
    if(n>99) return;
    digit175(p,cx-5*k-k/2,y,n/10,k,color);
    digit175(p,cx+k-k/2,y,n%10,k,color);
}

/* Transient readout above LISTO. Keep the centre available for Pelusa. */
static inline void battery175_draw(uint16_t *p,int pct,bool charging) {
    if(pct<0 || pct>100) return;
    int digits=pct==100?3:pct>=10?2:1;
    int left=240-(52+18*digits+22)/2;
    uint16_t color=charging?0x77b9:pct<=15?0xf9ee:0xfffe;
    for(int y=0;y<22;y++) for(int x=0;x<45;x++) {
        bool frame=x<2 || x>=39 || y<2 || y>=20;
        bool fill=x>=5 && x<5+(31*pct+50)/100 && y>=5 && y<17;
        if(x<41?(frame || fill):(y>=7 && y<15)) p[(56+y)*480+left+x]=color;
    }
    if(charging) for(int i=0;i<12;i++) for(int j=0;j<2;j++) {
        p[(66+j)*480+left+14+i]=0x0431;
        p[(61+i)*480+left+19+j]=0x0431;
    }
    left+=52;
    if(digits==3) { digit175(p,left,56,1,3,color); left+=18; }
    if(digits>=2) { digit175(p,left,56,(pct/10)%10,3,color); left+=18; }
    digit175(p,left,56,pct%10,3,color);
    left+=20;
    for(int i=0;i<17;i++) for(int j=0;j<3;j++)
        p[(58+i)*480+left+16-i+j]=color;
    for(int i=0;i<5;i++) for(int j=0;j<5;j++) {
        p[(57+i)*480+left+j]=color;
        p[(71+i)*480+left+14+j]=color;
    }
}
static inline void card175_draw(uint16_t *p,card175_t c,uint32_t elapsed) {
    const char *top="", *bottom="", *hint="";
    enum pelusa_gesture g=PELUSA_DUDA;
    const uint16_t white=0xfffe, mint=0x77b9, peach=0xfeb4;
    switch(c.kind) {
    case CARD_DAY:
        face_draw_gesture(p,PELUSA_CALENDARIO,elapsed);
        letters(p,c.day.partial?"RESUMEN PARCIAL":"HOY EN EMPREMTA",56,3,18,peach);
        if((!c.scope || (c.scope&VOICE_CALENDAR)) && c.day.events) {
            unsigned h=(c.day.first[0]-'0')*10+c.day.first[1]-'0';
            unsigned m=(c.day.first[2]-'0')*10+c.day.first[3]-'0';
            number175(p,201,97,h,5,white);
            number175(p,279,97,m,5,white);
            for(int j=0;j<5;j++) for(int i=0;i<5;i++)
                p[(104+j)*480+238+i]=p[(119+j)*480+238+i]=mint;
        }
        if(!c.scope || (c.scope&VOICE_CALENDAR)) number175(p,164,345,c.day.events,4,mint);
        if(!c.scope || (c.scope&VOICE_EMAIL)) number175(p,316,345,c.day.emails,4,mint);
        if(c.scope==VOICE_CALENDAR || c.scope==VOICE_EMAIL) {
            int x=c.scope==VOICE_CALENDAR?316:164;
            for(int j=355;j<359;j++) for(int i=-18;i<18;i++) if(i< -3 || i>3) p[j*480+x+i]=white;
        }
        /* The two counts refer to synchronized items, not unread messages. */
        letters(p,"CITAS       CORREOS",388,2,12,white);
        return;
    case CARD_LOADING: g=PELUSA_BUSCAR; top="EMPREMTA"; bottom="RESUMEN DE HOY"; break;
    case CARD_DISABLED: top="EMPREMTA"; bottom="SIN CONEXION"; hint="ACTIVA EMPREMTA"; break;
    case CARD_AUTH: top="EMPREMTA"; bottom="REVISA EL TOKEN"; break;
    case CARD_NETWORK: top="EMPREMTA"; bottom="SIN RESPUESTA"; hint="PRUEBA MAS TARDE"; break;
    case CARD_WASH:g=PELUSA_FELICITAR; top="LAVADORA"; bottom="CICLO TERMINADO"; break;
    case CARD_RETRAIN:top="PERFIL DE VOZ"; bottom="ENTRENA TU FRASE"; break;
    case CARD_UNCERTAIN:top="SIN CONFIRMACION"; bottom="REVISA EL ESTADO"; break;
    case CARD_CONFIRM:
        if(c.what==DEMO_EMAIL) { top="DEMO CORREO"; g=PELUSA_CORREO; }
        else if(c.what==DEMO_MEETING) { top="DEMO CITA"; g=PELUSA_CALENDARIO; }
        else if(c.what==CONFIRM_OPTIONS) top="CAMBIAR AJUSTES";
        else if(c.what==CONFIRM_NETWORK) top="CAMBIAR WIFI";
        else if(c.what==CONFIRM_ACCESS) top="CONSULTA PERSONAL";
        else if(c.what==CONFIRM_DAY) top="LEER MI RESUMEN";
        else if(c.what==CONFIRM_PANEL) top="ABRIR PANEL";
        else if(c.what==CONFIRM_LEARN) top="ENTRENAR VOZ";
        else top="BORRAR PERFIL";
        bottom="BOOT CONFIRMA"; hint="TOCA PARA CANCELAR"; break;
    case CARD_DEMO_OK: g=PELUSA_EXITO; top="DEMO CONFIRMADA"; bottom="SIN CAMBIOS"; break;
    case CARD_ERASED: g=PELUSA_EXITO; bottom="PERFIL BORRADO"; break;
    case CARD_CANCEL: g=PELUSA_RESPIRAR; bottom="CANCELADO"; break;
    case CARD_DONE:g=PELUSA_EXITO; bottom="LISTO"; break;
    case CARD_PAIR_FIRST:bottom="ENLAZA ANDROID"; hint="MANTEN PWR DOS SEG"; break;
    case CARD_DRAFT:g=PELUSA_CORREO; bottom="BORRADOR"; hint="REVISA EN ANDROID"; break;
    case CARD_LONG:bottom="TEXTO MUY LARGO"; hint="PRUEBA MAS CORTO"; break;
    case CARD_STORAGE: bottom="ERROR AL GUARDAR"; break;
    case CARD_MIC_ON: g=PELUSA_SALUDAR; bottom="MICRO ACTIVO"; break;
    case CARD_MIC_OFF: g=PELUSA_DORMIR; bottom="MICRO APAGADO"; hint="DOBLE PWR PARA ACTIVAR"; break;
    case CARD_USB: bottom="CONECTA USB"; break;
    default: return;
    }
    face_draw_gesture(p,g,elapsed);
    letters(p,top,82,3,18,peach);
    letters(p,bottom,355,3,18,white);
    letters(p,hint,394,2,12,mint);
}
