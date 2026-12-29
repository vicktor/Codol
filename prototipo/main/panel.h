#pragma once
#include <stddef.h>
#include <stdint.h>
#include "face.h"
#include "panel_data.h"

enum { SIDE = 360, LINES = 12 };
static inline const uint8_t *panel_lookup(const uint8_t id[4],size_t *len) {
    *len=0;
    if(id[0]!=0 || id[2]!=0x7f || id[3]!=0x7f) return NULL;
    if(id[1]==2) { *len=sizeof panel_02; return panel_02; }
    if(id[1]==0x7f) { *len=sizeof panel_7f; return panel_7f; }
    return NULL;
}

typedef struct { uint16_t x,y,w,h; } panel_window_t;

/* Upper half of the 172 < r <= 240 source annulus after 4:3 reduction.
 * Mirror vertically. The wide caps also include the BOX caption. Each
 * window fits the existing DMA buffer. Align x and width to six pixels
 * for both whole 4:3 groups and four-byte DMA transfers. The panel test
 * checks every projected pixel, even those dark at the current volume. */
static const panel_window_t halo_top[]={
    {90,  0,180,24},
    {66, 24,228,16},
    {48, 40,264,16},
    {36, 56,108,14}, {216, 56,108,14},
    {18, 70, 96,24}, {246, 70, 96,24},
    { 6, 94, 78,40}, {276, 94, 78,40},
    { 0,134, 60,46}, {300,134, 60,46}
};
/* Pelusa's 180x180 pose covers [112,247) on both axes at 360x360.
 * Round outwards to six columns and two rows. A 144x30 stripe fills
 * the existing DMA buffer. The smaller mouth fits a single transfer. */
static const panel_window_t body_windows[]={
    {108,112,144,30}, {108,142,144,30}, {108,172,144,30},
    {108,202,144,30}, {108,232,144,16}
};
enum { HALO_WINDOWS=2*sizeof halo_top/sizeof halo_top[0], FULL_WINDOWS=SIDE/LINES,
       BODY_WINDOWS=sizeof body_windows/sizeof body_windows[0] };
static inline unsigned panel_window_count(enum face_damage damage) {
    switch(damage) {
    case FACE_HALO: return HALO_WINDOWS;
    case FACE_MOUTH: return HALO_WINDOWS+1;
    case FACE_BODY: return HALO_WINDOWS+BODY_WINDOWS;
    default: return FULL_WINDOWS;
    }
}
static inline panel_window_t panel_window(unsigned i,enum face_damage damage) {
    if(damage!=FACE_HALO && damage!=FACE_MOUTH && damage!=FACE_BODY)
        return (panel_window_t){0,i*LINES,SIDE,LINES};
    /* Send the changing expression first, before the 22 halo windows. */
    if(damage==FACE_MOUTH) {
        if(!i) return (panel_window_t){168,178,24,22};
        i--;
    } else if(damage==FACE_BODY) {
        if(i<BODY_WINDOWS) return body_windows[i];
        i-=BODY_WINDOWS;
    }
    if(i<HALO_WINDOWS/2) return halo_top[i];
    panel_window_t r=halo_top[HALO_WINDOWS-1-i];
    r.y=SIDE-r.y-r.h;
    return r;
}

static inline uint16_t panel_wire(uint16_t c) {
    return (uint16_t)((c>>8)|(c<<8));
}
/* Pixel centres map each triplet to source offsets 0, 2 and 3.
 * Pack only the requested rectangle, high byte first on QSPI. */
static inline void panel_pack(uint16_t *dst,const uint16_t *src,panel_window_t r) {
    unsigned first=4*(r.x/3);
    for(unsigned row=r.y;row<r.y+r.h;++row) {
        const uint16_t *p=src+480*((4*row+2)/3)+first;
        for(unsigned x=0;x<r.w;x+=3,p+=4) {
            *dst++=panel_wire(p[0]);
            *dst++=panel_wire(p[2]);
            *dst++=panel_wire(p[3]);
        }
    }
}
