#pragma once
#include "face.h"

/* RGB565 after a fresh 480x480 face render, before scaling. Palette variants
 * share the original alpha, expressions and nine mouth frames. Only tint
 * bright warm fur, or saturated golden highlights. No framebuffer allocation. */
static inline void coat03_frame(uint16_t *pixels,unsigned kind,uint32_t fur,uint32_t accent,
                                enum face_damage damage) {
    if(!pixels || !kind || kind>2 || !fur || !accent || damage==FACE_HALO) return;
    /* Never tint a pixel twice. Incremental frames restore either the entire
     * unshifted body or its 32x28 mouth rectangle from the source atlas. */
    int left=damage==FACE_MOUTH?PELUSA_MOUTH_X:PELUSA_X;
    int right=left+(damage==FACE_MOUTH?PELUSA_MOUTH_W:PELUSA_SIZE);
    int top=damage==FACE_MOUTH?PELUSA_MOUTH_Y:damage==FACE_BODY?PELUSA_Y:134;
    int bottom=damage==FACE_MOUTH?top+PELUSA_MOUTH_H:damage==FACE_BODY?top+PELUSA_SIZE:346;
    for(int y=top;y<bottom;y++) {
        uint16_t *row=pixels+y*480;
        for(int x=left;x<right;x++) {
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
static inline void coat03_draw(uint16_t *pixels,unsigned kind,uint32_t fur,uint32_t accent) {
    coat03_frame(pixels,kind,fur,accent,FACE_FULL);
}
