#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Experimental preference for the pitch range of enrolled speech. Not
 * speaker authentication. Only run after a local phrase match, or when
 * training. No PCM stored. 16 kHz, downsample to 8 kHz, 40 ms windows. */
typedef struct { uint16_t hz[3]; } pitch03_t;
static inline unsigned pitch03_estimate(const int16_t *x,size_t n) {
    unsigned used=0;
    uint16_t f[40];
    if(!x) return 0;
    for(size_t a=0;a+640<=n && used<40;a+=800) {
        int32_t sum=0;
        int16_t y[320];
        for(unsigned i=0;i<320;i++) {
            y[i]=((int)x[a+2*i]+x[a+2*i+1])/512;
            sum+=y[i];
        }
        for(unsigned i=0;i<320;i++) y[i]-=sum/320;
        float best=.57f,prev=0.0f,before=0.0f;
        unsigned lag=0;
        for(unsigned j=21;j<=115;j++) {
            int32_t xy=0,energy=0;
            for(unsigned k=115;k<320;k++) {
                int u=y[k],v=y[k-j];
                xy+=u*v;
                energy+=u*u+v*v;
            }
            float score=j>114 || energy<500?0.0f:2.0f*xy/energy;
            if(prev>best && prev>=score && prev>before) { best=prev+.035f; lag=j-1; }
            before=prev;
            prev=score;
        }
        if(lag) {
            unsigned hz=8000/lag,i=used++;
            while(i && f[i-1]>hz) { f[i]=f[i-1]; --i; }
            f[i]=hz;
        }
    }
    return used>=3?f[used/2]:0;
}
static inline bool pitch03_ready(const pitch03_t *p) {
    for(int i=0;i<3;i++) if(p->hz[i]<70 || p->hz[i]>381) return false;
    return true;
}
static inline bool pitch03_near(const pitch03_t *p,unsigned hz) {
    int votes=0;
    for(int i=0;i<3;i++)
        if(hz*100>=p->hz[i]*72u && hz*100<=p->hz[i]*138u) votes++;
    return votes>=2;
}
