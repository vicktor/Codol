#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "scale175.h"

static uint16_t frame[480*480], pixels[DMA175], map[SIDE175];
static unsigned char hits[SIDE175][SIDE175];

static void check(enum face_damage damage)
{
    memset(hits,0,sizeof hits);
    unsigned total=0;
    for (unsigned i=0; i<scale175_count(damage); ++i) {
        rect175_t r=scale175_rect(damage,i);
        assert(r.w && r.h && r.w*r.h<=DMA175);
        assert(!((r.x|r.y|r.w|r.h|X_OFFSET175)&1));
        assert(r.x+r.w<=SIDE175 && r.y+r.h<=SIDE175);
        assert(r.x+X_OFFSET175+r.w<=480);
        scale175_pack(pixels,frame,map,r);
        unsigned p=0;
        for (int y=r.y; y<r.y+r.h; ++y) {
            for (int x=r.x; x<r.x+r.w; ++x) {
                unsigned c=frame[480*map[y]+map[x]];
                assert(pixels[p++]==((c>>8)|((c&255)<<8)));
                ++hits[y][x];
            }
        }
        total+=p;
    }
    for (int y=0; y<SIDE175; ++y) {
        for (int x=0; x<SIDE175; ++x) {
            int u=map[x], v=map[y];
            int d=(u-240)*(u-240)+(v-240)*(v-240);
            int halo=d>CODOL_FACE_CONTENT_RADIUS*CODOL_FACE_CONTENT_RADIUS && d<=240*240;
            int body=u>=PELUSA_X && u<PELUSA_X+PELUSA_SIZE && v>=PELUSA_Y && v<PELUSA_Y+PELUSA_SIZE;
            int mouth=u>=PELUSA_MOUTH_X && u<PELUSA_MOUTH_X+PELUSA_MOUTH_W &&
                      v>=PELUSA_MOUTH_Y && v<PELUSA_MOUTH_Y+PELUSA_MOUTH_H;
            if (damage==FACE_FULL || halo || (damage==FACE_BODY && body) ||
                    (damage==FACE_MOUTH && mouth)) assert(hits[y][x]);
            if (damage==FACE_HALO && body) assert(!hits[y][x]);
        }
    }
    if (damage==FACE_FULL) assert(total==SIDE175*SIDE175);
    if (damage==FACE_HALO || damage==FACE_MOUTH) assert(total<SIDE175*SIDE175*3/5);
    printf("CO5300 damage=%d, %u windows, %u pixels\n",damage,scale175_count(damage),total);
}

int main(void)
{
    for (int i=0; i<480*480; ++i) frame[i]=(uint16_t)(i*151+17);
    scale175_map(map);
    for (int i=0; i<SIDE175; ++i) assert(map[i]==(int)((i+0.5)*480.0/466.0));
    assert(map[0]==0 && map[465]==479);
    check(FACE_FULL);
    check(FACE_HALO);
    check(FACE_MOUTH);
    check(FACE_BODY);
    return 0;
}
