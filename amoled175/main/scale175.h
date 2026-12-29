#pragma once
#include <stdint.h>
#include "face.h"

enum { SIDE175=466, STRIPE175=12, DMA175=SIDE175*STRIPE175, X_OFFSET175=6 };
typedef struct { uint16_t x,y,w,h; } rect175_t;

/* Same nearest source pixel for a full or partial refresh. Precompute
 * once in internal RAM to avoid division per pixel in the PSRAM loop. */
static inline void scale175_map(uint16_t map[SIDE175])
{
    for (unsigned x=0; x<SIDE175; ++x) map[x]=(2*x+1)*240/SIDE175;
}

static inline void scale175_pack(uint16_t *dst, const uint16_t *src,
                                 const uint16_t *map, rect175_t r)
{
    for (unsigned y=r.y; y<r.y+r.h; ++y) {
        const uint16_t *row=src+480*map[y];
        for (unsigned x=r.x; x<r.x+r.w; ++x)
            *dst++=__builtin_bswap16(row[map[x]]); /* CO5300 MSB first */
    }
}

/* Bounds of the projected 172 < radius <= 240 annulus, rounded out
 * to even rows and columns. Mirrored at the bottom of the display.
 * The two central strips are sent just once. */
static const rect175_t cap175[]={
    {126,0,214,24}, {100,24,266,16}, {82,40,302,14},
    {68,54,330,12}, {56,66,354,14},
    {40,80,134,20}, {292,80,134,20},
    {26,100,110,24}, {330,100,110,24},
    {12,124,98,30}, {356,124,98,30},
    {0,154,88,44}, {378,154,88,44}
};
enum { CAP175=sizeof cap175/sizeof cap175[0], HALO175=2*CAP175+2,
       BODY175=6, FULL175=(SIDE175+STRIPE175-1)/STRIPE175 };

static inline unsigned scale175_count(enum face_damage damage)
{
    switch (damage) {
    case FACE_HALO: return HALO175;
    case FACE_MOUTH: return HALO175+1;
    case FACE_BODY: return HALO175+BODY175;
    default: return FULL175;
    }
}

static inline rect175_t scale175_rect(enum face_damage damage, unsigned i)
{
    if (damage==FACE_MOUTH) {
        if (!i) return (rect175_t){216,230,34,30};
        --i;
    } else if (damage==FACE_BODY) {
        if (i<BODY175) return (rect175_t){144,144+30*i,178,i==BODY175-1 ? 28 : 30};
        i-=BODY175;
    } else if (damage!=FACE_HALO) {
        unsigned y=i*STRIPE175;
        return (rect175_t){0,y,SIDE175,y+STRIPE175>SIDE175 ? SIDE175-y : STRIPE175};
    }
    if (i<CAP175) return cap175[i];
    if (i<CAP175+2) return (rect175_t){i==CAP175 ? 0 : 392,198,74,70};
    rect175_t r=cap175[HALO175-1-i];
    r.y=SIDE175-r.h-r.y;
    return r;
}
