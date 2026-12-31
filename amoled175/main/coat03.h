#pragma once
#include <stdint.h>

/* RGB565 after a fresh 480x480 face render, before scaling. Palette variants
 * share the original alpha, expressions and nine mouth frames. Only tint
 * bright warm fur, or saturated golden highlights. No framebuffer allocation. */
static inline void coat03_draw(uint16_t *pixels,unsigned kind,uint32_t fur,uint32_t accent) {
    if(!pixels || !kind || kind>2 || !fur || !accent) return;
    for(int y=134;y<346;y++) {
        uint16_t *row=pixels+y*480;
        for(int x=150;x<330;x++) {
            unsigned c=row[x],r=(c>>11)*8,g=((c>>5)&63)*4,b=(c&31)*8;
            if(r<152 || g<80 || r+8<g || g+8<b || r<b+8) continue;
            uint32_t tint=(g<r*3/4 || b<g/2)?accent:fur;
            unsigned light=(kind==1?r:(r+g+1)/2)+7;
            unsigned rr=((tint>>16)&255)*light>>8;
            unsigned gg=((tint>>8)&255)*light>>8;
            unsigned bb=(tint&255)*light>>8;
            row[x]=(uint16_t)(((rr&248)<<8)|((gg&252)<<3)|(bb>>3));
        }
    }
}
