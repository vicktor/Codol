#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

/* USB only, 10 ms blocks. Estimate the dominant speaker path on the
 * decimated reference, refine to one sample, subtract the fitted echo
 * and gate on residual energy. Never forward the playback microphone. */
typedef struct {
    int16_t ring[4096];
    unsigned index,lag,blocks,hot,noise;
    bool interrupted;
} echo02_t;
static inline unsigned echo02_abs(int x) { return x<0?(unsigned)-x:(unsigned)x; }
static inline float echo02_fit(const echo02_t *s,const int16_t *mic,unsigned lag,unsigned step,float *gain) {
    float xx=1.f, xy=0.f;
    unsigned start=s->index-160u-lag;
    for(unsigned i=0;i<160;i+=step) {
        float a=s->ring[(start+i)&4095u];
        xx+=a*a;
        xy+=a*mic[2*i];
    }
    *gain=xy/xx;
    if(*gain>8.f) *gain=8.f;
    if(*gain< -8.f) *gain= -8.f;
    return xy*xy/xx;
}
static inline bool echo02_frame(echo02_t *s,const int16_t *out,const int16_t *mic) {
    for(unsigned i=0;i<160;i++) s->ring[(s->index++)&4095u]=out[2*i];
    unsigned best=s->lag;
    float gain,quality=echo02_fit(s,mic,best,4,&gain);
    if(!(s->blocks%4)) {
        for(unsigned delay=0;delay<2400;delay+=4) {
            float q=echo02_fit(s,mic,delay,4,&gain);
            if(q>quality) { best=delay; quality=q; }
        }
    }
    unsigned from=best>4?best-4:0,to=best+4;
    if(to>2400) to=2400;
    for(unsigned lag=from;lag<=to;lag++) {
        float q=echo02_fit(s,mic,lag,4,&gain);
        if(q>quality) { best=lag; quality=q; }
    }
    s->lag=best;
    echo02_fit(s,mic,best,1,&gain);
    unsigned total=0,residual=0,cross=0;
    int previous=0;
    for(unsigned i=0;i<160;i++) {
        int direct=mic[2*i];
        int clean=direct-(int)(gain*s->ring[(s->index-160-best+i)&4095u]);
        total+=echo02_abs(direct);
        residual+=echo02_abs(clean);
        if(i && (clean<0)!=(previous<0)) ++cross;
        previous=clean;
    }
    s->blocks++;
    unsigned floor=s->noise<100?100:s->noise;
    if(s->blocks>=22 && residual>160u*(3*floor+80) && residual*10u>total*8u &&
       cross>=3 && cross<68) ++s->hot;
    else if(s->hot) --s->hot;
    s->interrupted=s->hot>=21;
    return s->interrupted;
}
