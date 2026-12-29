#include "gravity175.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static uint16_t img[480*480],scratch[240*240];
int main(void) {
    for(int x=-1;x<=1;x++) for(int y=-1;y<=1;y++) {
        memset(img,0,sizeof img);
        img[240*480+240]=1;
        img[110*480+240]=2;
        img[240*480+430]=3;
        img[407*480+240]=4;
        gravity175_draw(img,scratch,x?x*1100:45,y?y*1000:-50);
        assert(img[(240+10*y)*480+240+14*x]==1);
        assert(img[110*480+240]==2 && img[240*480+430]==3 && img[407*480+240]==4);
    }
    puts("gravity175 OK");
}
