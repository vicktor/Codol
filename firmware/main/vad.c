#include "vad.h"
#include <string.h>
void vad_reset(vad_t *v) {
    memset(v,0,sizeof(*v));
    v->noise=80;
}
/* A step in background level can occur while capturing a phrase. When the
 * energy stays well below the speech peak, look for a stable noise floor.
 * Require either broadband noise, very low frequencies, or a deep drop.
 * Keep the original quiet period and include the frames used to confirm it. */
static void track_floor(vad_t *v,const int16_t *b,unsigned level) {
    if(level>v->peak) v->peak=level;
    unsigned crossings=0;
    for(int i=1;i<FRAME;++i) crossings+=(b[i-1]<0)!=(b[i]<0);
    if(!level || level*3>v->peak || (level*10>v->peak && crossings>5 && crossings<110)) {
        v->floor_run=0;
        return;
    }
    if(!v->floor_run || level*4>v->floor_low*5 || level*5<v->floor_high*4) {
        v->floor_low=v->floor_high=level;
        v->floor_run=1;
        return;
    }
    if(level<v->floor_low) v->floor_low=level;
    if(level>v->floor_high) v->floor_high=level;
    if(++v->floor_run==5) {
        unsigned estimate=(v->floor_low+v->floor_high)/2;
        if(estimate>v->noise) {
            v->noise=estimate;
            if(v->quiet<4) v->quiet=4;
        }
        v->floor_run=0;
    }
}
/* A hum with a little hiss can have many raw zero crossings. Only check
 * stable onsets, using 1 ms means so brief sign changes cancel. Require
 * most of the signal to survive this averaging before calling it a hum. */
static bool steady_hum(const int16_t *b,unsigned level) {
    unsigned crossings=0, sum=0;
    int previous=0;
    for(int i=0;i<FRAME;i+=16) {
        int x=0;
        for(int j=0;j<16;++j) x+=b[i+j];
        if(i && (x<0)!=(previous<0)) ++crossings;
        previous=x;
        sum+=x<0?-x:x;
    }
    return crossings<=5 && sum*4>=level*FRAME*3;
}

static size_t feed(vad_t *v,const int16_t *b,int16_t *dst,size_t cap,bool wake) {
    if(!v || !b || !dst || cap<FRAME*PRE) return 0;
    unsigned level=0;
    for(int i=0;i<FRAME;++i) level+=(b[i]<0?-(int)b[i]:b[i]);
    level/=FRAME;
    v->energy=level<3200?level/32:100;
    unsigned threshold=v->noise*3+80;
    if(wake) {
        if(v->active) track_floor(v,b,level);
        unsigned margin=v->noise<16 ? 16 : (v->noise<35 ? v->noise : 35);
        threshold=v->hum ? v->noise*5/4+16 : v->noise*3/2+margin;
    }
    if(!v->active) {
        /* Settle quickly on a quiet microphone without learning from a loud onset. */
        if(wake && level<20 && v->noise>2*level) v->noise=(v->noise+level+1)/2;
        else if(level<threshold) v->noise=wake?(v->noise*7+level+4)/8:(v->noise*31+level+16)/32;
        v->hot=level>threshold?v->hot+1:0;
        memcpy(v->ring[v->index],b,FRAME*sizeof(*b));
        v->index=(v->index+1)%PRE;
        if(v->used<PRE) ++v->used;
        if(v->hot<3) return 0;
        /* A steady level after a sudden step is usually ambient noise. */
        if(wake) {
            unsigned lo=level, hi=level;
            for(unsigned j=1;j<3;++j) {
                unsigned k=(v->index+PRE-1-j)%PRE, prev=0;
                for(unsigned i=0;i<FRAME;++i) {
                    int x=v->ring[k][i];
                    prev+=x<0?-x:x;
                }
                prev/=FRAME;
                if(prev<lo) lo=prev;
                if(prev>hi) hi=prev;
            }
            if(hi*4<=lo*5) {
                unsigned crossings=0;
                for(unsigned i=1;i<FRAME;++i) crossings+=(b[i-1]<0)!=(b[i]<0);
                bool hum=crossings<=5 || (crossings<120 && steady_hum(b,level));
                if(hum || crossings>=120) {
                    v->noise=(hi+lo)/2;
                    v->hum=hum;
                    v->hot=0;
                    return 0;
                }
            }
        }
        for(unsigned j=0;j<v->used;++j)
            memcpy(dst+FRAME*j,v->ring[(v->index+PRE-v->used+j)%PRE],FRAME*sizeof(*b));
        v->size=v->used*FRAME;
        v->voiced=v->hot;
        v->peak=level;
        v->active=true;
    } else {
        if(v->size>cap-FRAME) { vad_reset(v); return 0; }
        memcpy(dst+v->size,b,FRAME*sizeof(*b));
        v->size+=FRAME;
        if(level>(wake?threshold/2:threshold)) ++v->voiced;
        v->quiet=level<=threshold?v->quiet+1:0;
    }
    unsigned pause=18;
    if(wake) {
        /* Ignore pre-roll and trailing silence when estimating word length. */
        size_t first=v->used-3;
        size_t span=v->size/FRAME-first-v->quiet;
        /* Drop a short isolated tap before it can consume the whole attempt.
         * For 160..240 ms bursts require an abrupt, decaying onset. */
        if(v->quiet==10 && span<=12) {
            unsigned onset=0;
            for(unsigned i=0;i<FRAME;++i) {
                int x=dst[first*FRAME+i];
                onset+=x<0?-x:x;
            }
            if(span<8 || onset*8>v->peak*FRAME*9) { vad_reset(v); return 0; }
        }
        /* Only a short first word gets extra time for the second word. */
        pause=span<20 ? WAKE_MAX_QUIET : WAKE_QUIET;
    }
    if(v->quiet<pause && v->size+FRAME<=cap) return 0;
    size_t n=v->size-(v->quiet>5?(v->quiet-5)*FRAME:0);
    if(wake && (v->voiced<8 || n<15u*FRAME)) n=0;
    vad_reset(v);
    return n;
}

size_t vad_feed(vad_t *v,const int16_t *b,int16_t *dst,size_t cap) {
    return feed(v,b,dst,cap,false);
}
size_t vad_feed_wake(vad_t *v,const int16_t *b,int16_t *dst,size_t cap) {
    return feed(v,b,dst,cap,true);
}
