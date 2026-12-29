#include "portal_screen.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "letters.h"

enum { INK=0x0842, TRACK=0x1947, SEA=0x77b9, CREAM=0xff35, SNOW=0xf7df, PINK=0xfe30 };
static void text(uint16_t *pixels,const char *s,int top,int scale,uint16_t color) {
    /* Only these static labels may use the firmware's A-Z font. */
    letters(pixels,s,top,scale,6*scale,color);
}
static void digits(uint16_t *p,const char *s,int top,int scale,uint16_t color) {
    static const uint8_t font[][5]={
      {62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},
      {24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},
      {54,73,73,73,54},{6,73,73,41,30},{0,0,96,0,0}
    };
    int n=(int)strlen(s);
    if(!n || n*scale*6>380) return;
    int x0=240-(6*n-1)*scale/2;
    for(int k=0;k<n;k++) {
        unsigned idx=s[k]=='.'?10:(unsigned)(s[k]-'0');
        if(idx>10) continue;
        for(int x=0;x<5;x++) for(int y=0;y<7;y++) {
            if(!(font[idx][x]&(1<<y))) continue;
            for(int j=0;j<scale;j++) for(int i=0;i<scale;i++)
                p[(top+y*scale+j)*480+x0+(k*6+x)*scale+i]=color;
        }
    }
}
static void pill(uint16_t *p,const char *s,uint16_t fill) {
    for(int y=-24;y<=24;y++) for(int x=-146;x<=146;x++) {
        int d=(x<0?-x:x)-122;
        if(d<=0 || d*d+y*y<=24*24) p[(y+340)*480+x+240]=fill;
    }
    text(p,s,330,3,INK);
}
void portal_screen(uint16_t *p,enum panel_stage stage,const char *pin,
                   const char *ip,const char *version,unsigned progress) {
    uint16_t accent=stage==WEB_PENDING?CREAM:
        (stage==WEB_INVALID || stage==WEB_FAILURE || stage==WEB_LOCK)?PINK:SEA;
    for(int i=0;i<480*480;i++) p[i]=INK;
    unsigned count=stage==WEB_UPLOAD?(progress>100?100:progress):100;
    for(int i=0;i<1200;i++) {
        float a=i*0.005235988f;
        float sine=sinf(a),cosine=cosf(a);
        for(int r=218;r<225;r++) {
            int x=240+lroundf(r*sine),y=240-lroundf(r*cosine);
            p[y*480+x]=(unsigned)i<count*12?accent:TRACK;
        }
    }
    text(p,"PANEL WEB",75,3,accent);
    if(stage==WEB_PAIR || stage==WEB_OPEN) {
        text(p,"CODOL LOCAL",128,5,SNOW);
        for(int y=157;y<163;y++) for(int x=237;x<243;x++) p[y*480+x]=SNOW;
        digits(p,ip,181,3,SEA);
        if(stage==WEB_PAIR) {
            text(p,"PIN",224,3,CREAM);
            digits(p,pin,257,7,SNOW);
        } else text(p,"CONECTADO",243,5,CREAM);
    } else if(stage==WEB_PENDING || stage==WEB_INSTALLING) {
        text(p,stage==WEB_PENDING?"FIRMA VALIDA":"INSTALANDO",147,4,SNOW);
        digits(p,version,206,3,accent);
        text(p,stage==WEB_PENDING?"PULSA BOOT":"MANTEN EL USB",269,4,SNOW);
    } else if(stage==WEB_UPLOAD) {
        char percent[5];
        snprintf(percent,sizeof percent,"%u",count);
        text(p,"RECIBIENDO",152,4,SNOW);
        digits(p,percent,209,8,SEA);
        text(p,"POR CIENTO",282,3,SNOW);
    } else {
        const char *message=stage==WEB_CONNECTING?"BUSCANDO WIFI":
            stage==WEB_NO_NETWORK?"FALTA WIFI":stage==WEB_LOCK?"PIN BLOQUEADO":
            stage==WEB_INVALID?"NO INSTALADO":"SIN CONEXION";
        text(p,message,174,4,SNOW);
        text(p,stage==WEB_NO_NETWORK?"USA INSTALAR USB":
               stage==WEB_LOCK?"VUELVE A ABRIR":
               stage==WEB_INVALID?"REVISA EL ARCHIVO":"CODOL",243,3,accent);
    }
    if(stage!=WEB_INSTALLING) pill(p,stage==WEB_PENDING?"TOCA Y CANCELA":"TOCA Y SAL",accent);
    text(p,"MICRO APAGADO",386,2,SNOW);
}
