#pragma once
#include <stddef.h>
#include <stdint.h>
#include "panel_data.h"

enum { SIDE = 360, LINES = 12 };
static inline const uint8_t *panel_lookup(const uint8_t id[4],size_t *len) {
    *len=0;
    if(id[0]!=0 || id[2]!=0x7f || id[3]!=0x7f) return NULL;
    if(id[1]==2) { *len=sizeof panel_02; return panel_02; }
    if(id[1]==0x7f) { *len=sizeof panel_7f; return panel_7f; }
    return NULL;
}
/* Pixel centres, 4:3 reduction in both axes. Swap to high byte first on QSPI. */
static inline void stripe(uint16_t *dst,const uint16_t *src,unsigned y) {
    for(unsigned row=y;row<y+LINES;++row) {
        const uint16_t *line=src+480*((4*row+2)/3);
        for(unsigned x=0;x<SIDE;++x) {
            uint16_t c=line[(4*x+2)/3];
            *dst++=(uint16_t)((c>>8)|(c<<8));
        }
    }
}
