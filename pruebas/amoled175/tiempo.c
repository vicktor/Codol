/* Offline capture of the exact 466 x 466 big-endian RGB565 stream. */
#include "companion175.h"
#include "scale175.h"
#include <stdio.h>
static uint16_t src[480*480], map[SIDE175], dst[SIDE175*SIDE175];
int main(void) {
    scale175_map(map);
    for(unsigned i=0;i<7;i++) {
        phone175_t v;
        companion175_demo(&v,i,0);
        for(unsigned j=0;j<45;j++) {
            companion175_draw(src,&v,j*1000/15);
            for(unsigned k=0;k<scale175_count(FACE_FULL);k++) {
                rect175_t r=scale175_rect(FACE_FULL,k);
                scale175_pack(dst+SIDE175*r.y,src,map,r);
            }
            for(int y=0;y<SIDE175;y++) for(int x=0;x<SIDE175;x++) {
                int a=2*x+1-SIDE175, b=2*y+1-SIDE175;
                if(a*a+b*b>SIDE175*SIDE175) dst[SIDE175*y+x]=0;
            }
            if(fwrite(dst,1,sizeof dst,stdout)!=sizeof dst) return 1;
        }
    }
    return 0;
}
