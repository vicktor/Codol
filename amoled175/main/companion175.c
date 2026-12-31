#include "companion175.h"
#include "sky175.h"
#include "wire02.h"
#include "letters.h"
#include <stdio.h>
#include <string.h>

static bool valid_code(unsigned c) {
    switch(c) {
        case 0: case 1: case 2: case 3: case 45: case 48:
        case 51: case 53: case 55: case 56: case 57: case 61: case 63:
        case 65: case 66: case 67: case 71: case 73: case 75: case 77:
        case 80: case 81: case 82: case 85: case 86: case 95: case 96: case 99: return true;
        default: return false;
    }
}
static bool printable(const uint8_t *b,size_t n) {
    for(size_t i=0;i<n;i++) if(!b[i] || !strchr(" ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,-:?!/@+",b[i])) return false;
    return true;
}
int companion175_receive(fragments175_t *f,delivery175_t *out,const uint8_t *b,size_t n,uint32_t now) {
    *out=(delivery175_t){.received=now};
    if(n==1 && b[0]=='X') {
        *f=(fragments175_t){0};
        out->type='X';
        return 1;
    }
    if(n!=PHONE175_FRAME) goto reject;
    if(b[0]=='W' || b[0]=='w') {
        *f=(fragments175_t){0};
        unsigned wind=b[8]+256u*b[9], rain=b[6]+256u*b[7];
        if(!valid_code(b[1]) || b[2]>1 || b[3]>200 || b[4]>200 || b[5]>100 ||
           rain>5000 || wind>500 || b[10]>23 || b[11]>59 || !printable(b+12,8)) goto reject;
        out->sky=(weather175_t){.code=b[1],.day=b[2],.temp=b[3]-100,.feels=b[4]-100,
            .humidity=b[5],.rain10=rain,.wind=wind,.hour=b[10],.minute=b[11]};
        memcpy(out->sky.city,b+12,8);
        out->type=b[0];
        return 1;
    }
    if(b[0]!='N' && b[0]!='F') {
        if(b[0]=='L' ? (!b[1] || b[1]>12 || !printable(b+2,18)) : !wire02_command(b)) goto reject;
        *f=(fragments175_t){0};
        out->type=b[0];
        memcpy(out->text,b,n);
        return 1;
    }
    if(b[0]=='N' && !printable(b+2,18)) goto reject;
    if(!b[1]) *f=(fragments175_t){.start=now,.kind=b[0]};
    if(f->kind!=b[0]) goto reject;
    if(b[1]!=f->part || f->part>=6 || now-f->start>=5000) goto reject;
    memcpy(f->text+18*f->part,b+2,18);
    if(++f->part<6) return 0;
    if(b[0]=='F' && !wire02_wifi((const uint8_t *)f->text)) goto reject;
    out->type=b[0];
    memcpy(out->text,f->text,sizeof out->text);
    *f=(fragments175_t){0};
    return 1;
reject:
    *f=(fragments175_t){0};
    return -1;
}

void companion175_demo(phone175_t *v,unsigned i,uint32_t now) {
    static const uint8_t codes[]={63,45,0,2,95,75,0};
    i%=sizeof codes;
    *v=(phone175_t){.page=PHONE_DEMO,.since=now,.number=i,.sky={
        .code=codes[i],.day=i!=6,.rain10=i==0?13:i==4?26:0,.wind=i==4?37:11,
        .temp=i==5?-2:i==2?28:12,.feels=i==5?-6:i==2?31:10,.humidity=i==2?40:89}};
}
bool companion175_visible(const phone175_t *v,uint32_t now,bool usb) {
    uint32_t age=now-v->since;
    switch(v->page) {
        case PHONE_PAIR: case PHONE_CHECK: return usb && age<90000;
        case PHONE_SKY: case PHONE_DEMO: return age<(usb?18000u:5500u);
        case PHONE_NOTICE: return usb && age<10000;
        case PHONE_OK: case PHONE_FAILED: return usb && age<2000;
        default: return false;
    }
}

/* The shared alphabet only accepts uppercase A-Z. Route every other
 * character through a bounded second font, including radio input. */
static void line(uint16_t *p,const char *s,int top,int k,uint16_t color) {
    static const char keys[]="0123456789.,-:?!/@+%*";
    static const uint8_t font[][5]={
      {62,81,73,69,62},{0,66,127,64,0},{66,97,81,73,70},{33,65,69,75,49},
      {24,20,18,127,16},{39,69,69,69,57},{60,74,73,73,48},{1,113,9,5,3},
      {54,73,73,73,54},{6,73,73,41,30},{0,96,96,0,0},{0,64,48,0,0},
      {8,8,8,8,8},{0,54,54,0,0},{2,1,81,9,6},{0,0,95,0,0},
      {64,48,8,6,1},{62,65,93,85,30},{8,8,62,8,8},{99,19,8,100,99},{6,9,9,6,0}
    };
    while(*s==' ') s++;
    int n=(int)strlen(s);
    while(n && s[n-1]==' ') n--;
    if(!n || k<1 || n>480/(6*k) || top<0 || top+7*k>480) return;
    int x0=240-(6*n-1)*k/2;
    for(int i=0;i<n;i++) {
        int left=x0+6*i*k;
        if(s[i]>='A' && s[i]<='Z') {
            /* Offset by full rows first to keep the pointer inside the frame. */
            char str[]={s[i],0};
            letters(p+480*top+left-(240-5*k/2),str,0,k,k*6,color);
            continue;
        }
        const char *key=strchr(keys,s[i]);
        if(!key) continue;
        for(int x=0;x<5;x++) for(int y=0;y<7;y++) if(font[key-keys][x]&(1<<y))
            for(int j=0;j<k;j++) for(int h=0;h<k;h++)
                p[(top+y*k+j)*480+left+x*k+h]=color;
    }
}
static void notice_line(uint16_t *p,const char *s,int n,int top,uint16_t color) {
    char field[23]={0};
    memcpy(field,s,n);
    line(p,field,top,3,color);
}
void companion175_action(uint16_t *p,const char text[109],const char *title,bool confirm) {
    memset(p,0,480*480*sizeof *p);
    line(p,title,75,3,0x77b9);
    /* 18 columns x 6 rows inside the round safe area. No elision. */
    int rows=((int)strlen(text)+17)/18;
    int top=235-rows*18;
    if(rows<=2 && !strcmp(title,"ILUMINACION")) {
        /* Warm bulb with a soft halo. It labels the target, not its state. */
        for(int y=-68;y<=74;y++) for(int x=-68;x<=68;x++) {
            int r=x*x+y*y, ax=x<0?-x:x;
            if(r>4624) continue;
            unsigned h=(unsigned)(4624-r)*12/4624;
            uint16_t c=(uint16_t)((h<<11)|(h<<5)|(h>>2));
            if((r>=840 && r<=1089 && y<26) ||
               (ax>=14 && ax<=18 && y>=23 && y<=34) ||
               (ax<=16 && ((y>=33 && y<=37) || (y>=41 && y<=45))) ||
               (ax<=9 && y>=49 && y<=52) ||
               (r>1800 && r<2830 && ((ax<=2 && y<0) || (y>=-2 && y<=2) ||
                    (y<0 && ax+y>=-3 && ax+y<=3))) ||
               (ax<=2 && y>=6 && y<26) || (y>=-5 && y<10 && ax+y>=6 && ax+y<=10))
                c=0xff12;
            p[(174+y)*480+240+x]=c;
        }
        top=rows==1?266:246;
    }
    for(int row=0;row<rows;row++) notice_line(p,text+18*row,18,top+36*row,0xfffe);
    if(confirm) {
        line(p,"BOOT CONFIRMA",362,3,0xfeb4);
        line(p,"TOCA PARA CANCELAR",403,2,0x77b9);
    }
}
static const char *condition(const weather175_t *w) {
    int c=w->code;
    if(c>=95) return "TORMENTA";
    if((c>=71 && c<=77) || c>=85) return "NIEVE";
    if(c>=80) return "CHUBASCOS";
    if(c>=61) return "LLUVIA";
    if(c>=51) return "LLOVIZNA";
    if(c>=45) return "NIEBLA";
    if(c>=2) return "NUBLADO";
    if(c==1) return "POCAS NUBES";
    return w->day?"DESPEJADO":"NOCHE CLARA";
}
void companion175_draw(uint16_t *p,const phone175_t *v,uint32_t elapsed) {
    const uint16_t white=0xffff,mint=0x77ba,pale=0xcefc;
    char buf[64];
    if(v->page==PHONE_SKY || v->page==PHONE_DEMO) {
        const weather175_t *w=&v->sky;
        sky175_draw(p,w->code,w->day,w->rain10,w->wind,elapsed);
        if(v->page==PHONE_DEMO) strcpy(buf,"DEMO");
        else snprintf(buf,sizeof buf,"%.8s %02u:%02u",w->city,(unsigned)w->hour,(unsigned)w->minute);
        line(p,buf,42,3,white);
        snprintf(buf,sizeof buf,"%d*",w->temp);
        line(p,buf,206,11,white);
        line(p,condition(w),300,3,mint);
        snprintf(buf,sizeof buf,"SENSACION %d*  %u%% HR",w->feels,(unsigned)w->humidity);
        line(p,buf,344,2,white);
        snprintf(buf,sizeof buf,"%d.%d MM   %u KM/H",w->rain10/10,w->rain10%10,(unsigned)w->wind);
        line(p,buf,376,2,pale);
        line(p,v->page==PHONE_DEMO?"TOCA PARA CAMBIAR":"LLUVIA 15 MIN",413,2,mint);
        return;
    }
    memset(p,0,480*480*sizeof *p);
    if(v->page==PHONE_NOTICE) {
        notice_line(p,v->notice,14,70,mint);
        notice_line(p,v->notice+14,22,133,white);
        for(int i=0;i<4;i++) notice_line(p,v->notice+36+18*i,18,200+40*i,pale);
        line(p,"TOCA PARA CERRAR",391,2,mint);
    } else if(v->page==PHONE_PAIR || v->page==PHONE_CHECK) {
        bool verify=v->page==PHONE_CHECK;
        line(p,"MI CODOL",103,4,mint);
        line(p,verify?"COMPARA EN ANDROID":"PIN BLUETOOTH",167,3,pale);
        snprintf(buf,sizeof buf,"%06u",(unsigned)v->number);
        line(p,buf,219,9,white);
        line(p,"TOCA PARA CANCELAR",354,2,mint);
    } else {
        line(p,"MI CODOL",153,4,mint);
        line(p,v->page==PHONE_OK?"CONECTADO":"SIN ENLACE",236,5,white);
    }
}
