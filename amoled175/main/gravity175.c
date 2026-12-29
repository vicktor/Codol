#include "gravity175.h"
#include <math.h>
#include <string.h>

static int tilt(int mg) {
    if(mg>1000) mg=1000;
    if(mg< -1000) mg=-1000;
    return mg>60?mg-60:mg< -60?mg+60:0;
}

void gravity175_draw(uint16_t *pixels,uint16_t *scratch,int tilt_x,int tilt_y) {
    int x=tilt(tilt_x), y=tilt(tilt_y);
    if((!x && !y) || !pixels || !scratch) return;
    /* Inverse rotation around the sprite centre. Two trig calls per frame,
     * then fixed-point increments instead of trig per pixel. The corners
     * of the crop are inside the black gap before the halo. */
    const int unit=16384, half=120;
    const float angle=x*0.00019f;
    const int c=lroundf(cosf(angle)*unit), s=lroundf(sinf(angle)*unit);
    const int dx=x*14/940, dy=y*10/940;
    for(int row=0;row<240;row++)
        memcpy(scratch+240*row,pixels+(row+120)*480+120,240*sizeof *pixels);
    for(int row=0;row<240;row++) {
        int u=half*unit+unit/2+(-half-dx)*c+(row-half-dy)*s;
        int v=half*unit+unit/2-(-half-dx)*s+(row-half-dy)*c;
        uint16_t *out=pixels+(row+120)*480+120;
        for(int col=0;col<240;col++,u+=c,v-=s)
            out[col]=((unsigned)u<240*unit && (unsigned)v<240*unit)
                          ?scratch[(v>>14)*240+(u>>14)]:0;
    }
}
