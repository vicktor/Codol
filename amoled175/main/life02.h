#pragma once
#include "face.h"
#include "wire02.h"
#include <time.h>

/* Deterministic short scenes. No clocks, wakeups or network jobs of their
 * own. They advance only when the USB home screen is already being drawn. */
enum effect02 { FX_NONE,FX_RAIN,FX_HOT,FX_COLD,FX_SLEEP,FX_PET,FX_DIZZY,FX_LIFT,FX_STRETCH };
typedef struct {
    uint32_t last,day,loud_at;
    unsigned hour;
    enum effect02 effect;
    uint8_t warmth;
    bool started;
} life02_t;
static inline bool life02_rain(const weather175_t *w) {
    return w->rain10 || (w->code>=51 && w->code<=67) ||
        (w->code>=80 && w->code<=82) || w->code>=95;
}
static inline enum pelusa_gesture life02_idle(life02_t *life,uint32_t now,time_t epoch,
         int offset,const options02_t *opt,const weather175_t *sky,bool loud) {
    time_t local=epoch+offset*900;
    struct tm tm={0};
    bool clock=epoch>=1704067200 && gmtime_r(&local,&tm);
    unsigned hour=clock?(unsigned)tm.tm_hour:12u;
    if(!life->started) {
        life->started=true; life->hour=24; life->last=now;
        life->effect=FX_NONE;
        return PELUSA_SALUDAR;
    }
    if(loud && now-life->loud_at>30000 && now-life->last>3000) {
        life->last=life->loud_at=now;
        life->effect=FX_NONE;
        return PELUSA_PREOCUPARSE;
    }
    if(now-life->last<45000) return PELUSA_GESTURES;
    life->last=now;
    life->effect=FX_NONE;
    if(clock && life->day!=(uint32_t)(local/86400) &&
       opt->month==tm.tm_mon+1 && opt->day==tm.tm_mday && !wire02_is_quiet(*opt,hour)) {
        life->day=(uint32_t)(local/86400); return PELUSA_CUMPLEANOS;
    }
    if(life->hour!=hour) {
        life->hour=hour;
        if(hour>=6 && hour<=9) { life->effect=FX_STRETCH; return PELUSA_SALUDAR; }
        if(hour>=22 || hour<6) { life->effect=FX_SLEEP; return PELUSA_HABLAR; }
    }
    if(clock && (hour>=22 || hour<6)) { life->effect=FX_SLEEP; return PELUSA_DORMIR; }
    if(sky && life02_rain(sky)) { life->effect=FX_RAIN; return PELUSA_DUDA; }
    if(sky && sky->feels<=7) { life->effect=FX_COLD; return PELUSA_PREOCUPARSE; }
    if(sky && sky->feels>=30) { life->effect=FX_HOT; return PELUSA_RESPIRAR; }
    if(life->warmth) { life->warmth--; return PELUSA_ABRAZO; }
    return (now/45000)%2?PELUSA_PARPADEAR:PELUSA_DORMIR;
}
static inline void life02_dot(uint16_t *p,int x,int y,int r,uint16_t c) {
    for(int j=-r;j<=r;j++) for(int i=-r;i<=r;i++)
        if((unsigned)(x+i)<480 && (unsigned)(y+j)<480 && i*i+j*j<=r*r)
            p[(y+j)*480+x+i]=c;
}
static inline void life02_draw(uint16_t *p,enum effect02 fx,uint32_t ms) {
    if(fx==FX_NONE) return;
    unsigned step=ms/20;
    int wave=(int)(step%20)-10;
    if(wave<0) wave= -wave;
    if(fx==FX_RAIN) {
        for(int i=0;i<36;i++) {
            int x=62+(i*83)%352,y=45+(int)((step*8+i*31)%328);
            if(y<95 || x<136 || x>344)
                for(int j=0;j<10;j++) life02_dot(p,x-j/4,y+j,1,0x873f);
        }
        int y=146+wave;
        for(int j=0;j<96;j++) life02_dot(p,319,y+j,2,0xfef5);
        for(int i=-101;i<=101;i++) {
            int roof=y-53+i*i/190;
            for(int j=roof;j<y-((i+102)%40-20)*((i+102)%40-20)/65;j++)
                life02_dot(p,240+i,j,0,(i+102)/40%2?0xfcec:0xfaeb);
        }
        life02_dot(p,240,y-54,5,0xfef5);
    } else if(fx==FX_HOT) {
        for(int b=0;b<4;b++) for(int k=0;k<32;k++) {
            int t=(int)(step*2+b*16+k/5)%64;
            int x=t<32?t-16:48-t;
            int y=(t+16)%64; y=y<32?y-16:48-y;
            life02_dot(p,353+x*k/16,232+y*k/16,2+k/7,0x77ba);
        }
        life02_dot(p,353,232,6,0xffdb);
    } else if(fx==FX_COLD) {
        for(int i=0;i<22;i++) {
            int x=85+(i*43)%313,y=80+(int)((step*2+i*113)%320);
            if(x<151 || x>330 || y<140 || y>331) life02_dot(p,x,y,2+i%3,0xceff);
        }
        for(int i=0;i<100;i++) life02_dot(p,190+i,276-(i-50)*(i-50)/300,7,i%30<15?0x5d5f:0x9e5f);
    } else if(fx==FX_SLEEP) {
        for(int k=0;k<3;k++) {
            int x=316+18*k,y=168-k*24-wave;
            for(int i=0;i<13;i++) {
                life02_dot(p,x+i,y,1,0xcefc); life02_dot(p,x+i,y+14,1,0xcefc);
                life02_dot(p,x+12-i,y+1+i,1,0xcefc);
            }
        }
    } else if(fx==FX_PET) {
        for(int k=0;k<3;k++) {
            int x=178+60*k,y=149-(int)((step+k*17)%47);
            life02_dot(p,x-5,y,6,0xfa99); life02_dot(p,x+5,y,6,0xfa99);
            for(int i=0;i<11;i++) life02_dot(p,x,y+2+i,10-i,0xfa99);
        }
    } else if(fx==FX_DIZZY) {
        for(int k=0;k<7;k++) {
            int t=(int)(step+6*k)%42;
            int x=t<21?t-10:31-t;
            life02_dot(p,240+x*8,130+(t<21?1:-1)*(100-x*x)/6,4,0xff6a);
        }
    }
}
