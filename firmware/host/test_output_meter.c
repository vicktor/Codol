#include "output_meter.h"
#include <assert.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

/* Simular ambos formatos de I2S con una sucesión de ventanas que da
 * varias vueltas al anillo, incluido el desbordamiento del contador. */
static void simulate(unsigned n,unsigned stride,unsigned skip,unsigned scale) {
    output_meter_t m={0};
    uint8_t bytes[240*6];
    int16_t window[METER_WINDOW]={0};
    atomic_store(&m.end,UINT_MAX-102);
    output_meter_start(&m);
    unsigned nonzero=0;
    for(unsigned packet=0;packet<80;packet++) {
        memset(bytes,0xa5,sizeof bytes);
        memmove(window,window+n,(METER_WINDOW-n)*sizeof *window);
        unsigned sum=0;
        for(unsigned i=0;i<n;++i) {
            unsigned k=packet*n+i;
            int x=packet<65?(int)(870*sin(.045*k)+410*sin(.172*k)+220*sin(.39*k)):0;
            window[METER_WINDOW-n+i]=(int16_t)(x*4);
            sum+=(x<0?-x:x);
            bytes[stride*i+skip]=(uint8_t)x;
            bytes[stride*i+skip+1]=(uint8_t)((uint16_t)x>>8);
        }
        output_meter_push(&m,bytes+skip,n,stride,scale);
        unsigned level=sum/(n*scale);
        assert(output_meter_level(&m)==(level>100?100:level));
        unsigned mouth=output_meter_mouth(&m);
        assert(mouth==codol_viseme(window,METER_WINDOW) && mouth<=8);
        nonzero+=mouth!=0;
        if(packet>=70) assert(!mouth);
    }
    assert(nonzero>0);
    output_meter_stop(&m);
    assert(!output_meter_level(&m) && !output_meter_mouth(&m));
    for(unsigned i=0;i<METER_PAIRS;i++) assert(atomic_load(&m.pairs[i])==0);
}
int main(void) {
    simulate(240,6,1,16);
    simulate(160,4,0,8);
    puts("A2 y BOX. Audio enviado, nivel, visema y cierre tras el silencio verificados.");
    return 0;
}
