#pragma once
#include "companion175.h"
#include <string.h>

/* Payloads are explicitly encoded. No on-wire C struct layout, pointers or keys. */
enum { V2_SIZE=20 };
typedef struct {
    uint8_t tag,bright,volume,lift,gestures,desk,face,provider,voice,style;
    uint8_t personal,conversation,sensitivity,quiet_from,quiet_to,month,day;
    int8_t second_q;
    uint8_t proactive,reserved;
} options02_t;
_Static_assert(sizeof(options02_t)==V2_SIZE,"Wire layout");
static inline uint32_t wire02_read(const uint8_t *p) {
    return p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static inline void wire02_u16(uint8_t *p,uint32_t v) {
    if(v>65535) v=65535;
    p[0]=v; p[1]=v>>8;
}
static inline bool wire02_zero(const uint8_t *p,size_t n) {
    for(size_t i=0;i<n;i++) if(p[i]) return false;
    return true;
}
static inline bool wire02_settings(options02_t s) {
    static const uint8_t days[]={0,31,29,31,30,31,30,31,31,30,31,30,31};
    return s.tag=='S' && s.bright>=5 && s.bright<=100 && s.volume<=100 &&
        s.lift<=1 && s.gestures<=1 && s.desk<=5 && s.face<=2 &&
        s.provider<=2 && s.voice<=(s.provider==1?10:s.provider==2?30:0) &&
        s.style<=3 && s.personal<=3 && s.conversation<=1 && s.sensitivity<=2 &&
        s.quiet_from<24 && s.quiet_to<24 && s.month<=12 && s.day<=days[s.month] &&
        (!s.month || s.day) && s.second_q>=-48 && s.second_q<=56 &&
        s.proactive<=1 && s.reserved==0;
}
static inline bool wire02_is_quiet(options02_t s,unsigned hour) {
    return s.quiet_from<=s.quiet_to ? hour>=s.quiet_from && hour<s.quiet_to :
                                      hour>=s.quiet_from || hour<s.quiet_to;
}
static inline bool wire02_wifi(const uint8_t *w) {
    const uint8_t *ssid=memchr(w,0,33),*password=memchr(w+33,0,64);
    if(!ssid || ssid==w || !password || password<w+41) return false;
    for(int i=0;i<97;i++) if(w[i] && w[i]<32) return false;
    return wire02_zero(ssid,(size_t)(w+33-ssid)) && wire02_zero(password,(size_t)(w+108-password));
}
static inline bool wire02_command(const uint8_t *b) {
    uint32_t value=wire02_read(b+2);
    switch(b[0]) {
        case 'K': /* variant, RGB pairs, persona, assistant, personal memory, pitch preference */
            return b[1]<=2 && b[8]<=3 && b[9]<=1 && b[10]<=b[9] &&
                b[11]<=1 && wire02_zero(b+12,8);
        case 'H': return b[1]==1 && wire02_zero(b+2,18);
        case 'T': return wire02_read(b+1)>=1704067200u && wire02_read(b+1)<=4102444800u &&
                     (int8_t)b[5]>=-48 && (int8_t)b[5]<=56 && wire02_zero(b+6,14);
        case 'S': { options02_t s; memcpy(&s,b,sizeof s); return wire02_settings(s); }
        case 'P': return wire02_zero(b+1,19);
        case 'B': return b[1]<=5 && wire02_zero(b+2,18);
        case 'A':
            if(!wire02_zero(b+10,10) || (b[1]!=12 && !wire02_zero(b+6,4))) return false;
            switch(b[1]) {
                case 1:return value>0 && value<=86400;
                case 2:return value<=86400;
                case 3:return value<1440;
                case 4:return value<=2;
                case 5:case 6:case 7:case 8:case 11:return value==0;
                case 10:return value>=1 && value<=30;
                case 12:return value<=1;
                default:return false;
            }
        case 'G':
            if(!b[1] || b[1]>8) return false;
            for(int i=0;i<b[1];i++) if(!b[2+i] || b[2+i]>21) return false;
            return wire02_zero(b+2+b[1],18-b[1]);
        case 'R':return wire02_read(b+1)>0 && wire02_read(b+1)<=INT32_MAX && wire02_zero(b+5,15);
        default:return false;
    }
}

typedef struct {
    uint8_t metrics[20],event,part;
    uint32_t event_at,reply_at,id;
    char draft[56];
} feedback02_t;
static inline void wire02_draft(feedback02_t *q,uint32_t id,const char *s,uint32_t ms) {
    memset(q->draft,' ',sizeof q->draft);
    size_t n=strlen(s);
    if(n>sizeof q->draft) { q->id=0; return; } /* never send a silent truncation */
    memcpy(q->draft,s,n);
    q->part=0; q->id=id; q->reply_at=ms;
}
static inline void wire02_out(feedback02_t *q,uint8_t out[20],uint32_t ms) {
    if(q->id && ms-q->reply_at<15000 && q->part<4) {
        out[0]='R';
        for(int i=0;i<4;i++) out[i+1]=q->id>>(8*i);
        out[5]=q->part;
        memcpy(out+6,q->draft+14*q->part,14);
        if(++q->part<4) return;
    } else {
        memcpy(out,q->metrics,20);
        out[0]='D'; out[1]=2;
        out[2]=ms-q->event_at<5000?q->event:0;
        q->event=0;
    }
    q->id=0;
    memset(q->draft,0,sizeof q->draft);
}
