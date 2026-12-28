#include "vad.h"
#include <string.h>
void vad_reset(vad_t *v) {
    memset(v,0,sizeof(*v));
    v->noise=80;
}
size_t vad_feed(vad_t *v,const int16_t *b,int16_t *dst,size_t cap) {
    if(!v || !b || !dst || cap<FRAME*PRE) return 0;
    unsigned level=0;
    for(int i=0;i<FRAME;++i) level+=(b[i]<0?-(int)b[i]:b[i]);
    level/=FRAME;
    v->energy=level<3200?level/32:100;
    unsigned threshold=v->noise*3+80;
    if(!v->active) {
        if(level<threshold) v->noise=(v->noise*31+level+16)/32;
        v->hot=level>threshold?v->hot+1:0;
        memcpy(v->ring[v->index],b,FRAME*sizeof(*b));
        v->index=(v->index+1)%PRE;
        if(v->used<PRE) ++v->used;
        if(v->hot<3) return 0;
        for(unsigned j=0;j<v->used;++j)
            memcpy(dst+FRAME*j,v->ring[(v->index+PRE-v->used+j)%PRE],FRAME*sizeof(*b));
        v->size=v->used*FRAME;
        v->active=true;
    } else {
        if(v->size>cap-FRAME) { vad_reset(v); return 0; }
        memcpy(dst+v->size,b,FRAME*sizeof(*b));
        v->size+=FRAME;
        v->quiet=level<=threshold?v->quiet+1:0;
    }
    if(v->quiet<18 && v->size+FRAME<=cap) return 0;
    size_t n=v->size-(v->quiet>5?(v->quiet-5)*FRAME:0);
    vad_reset(v);
    return n;
}
