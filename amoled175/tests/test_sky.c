#include "sky175.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>

enum { SIDE=480, AREA=SIDE*SIDE, GUARD=64 };
static uint16_t storage[AREA+2*GUARD], previous[AREA];
static uint16_t *const frame=storage+GUARD;

static void draw(unsigned wmo, bool day, unsigned rain, unsigned wind, uint32_t ms)
{
    memset(storage,0x5a,sizeof storage);
    sky175_draw(frame,wmo,day,rain,wind,ms);
    for(int i=0;i<GUARD;i++) {
        assert(storage[i]==0x5a5a);
        assert(storage[GUARD+AREA+i]==0x5a5a);
    }
}

static int changes(void)
{
    int n=0;
    for(int i=0;i<AREA;i++) n+=frame[i]!=previous[i];
    return n;
}

static unsigned brightness(int y1, int y2)
{
    unsigned sum=0;
    for(int y=y1;y<y2;y++) for(int x=160;x<320;x++)
        sum+=(frame[y*SIDE+x]>>5)&63;
    return sum/(160*(unsigned)(y2-y1));
}

int main(void)
{
    /* A full frame is independent of the previous view, even on first
     * use. Native RGB565 must preserve the hot disc and blue sky. */
    draw(0,true,0,10,1350);
    memcpy(previous,frame,sizeof previous);
    assert(frame[130*SIDE+240]==0xffff);
    uint16_t sky=frame[105*SIDE+90];
    assert((sky&31)>(sky>>11));
    assert(brightness(95,165)>40);
    assert(brightness(275,399)<12);
    memset(frame,0,sizeof previous);
    sky175_draw(frame,0,true,0,10,1350);
    assert(changes()==0);
    draw(0,false,0,10,1350);
    assert(brightness(95,165)<30);
    assert(changes()>AREA/2);

    /* Each family moves even with no wind; no state accumulates between
     * visits to the card. Include the storm flash and clock wrap. */
    static const unsigned codes[]={0,1,2,3,45,48,51,55,61,67,71,77,80,82,85,86,95,99};
    for(unsigned i=0;i<sizeof codes/sizeof codes[0];i++) for(int day=0;day<2;day++) {
        unsigned code=codes[i];
        draw(code,day,0,0,368);
        memcpy(previous,frame,sizeof previous);
        draw(code,day,0,0,1931);
        assert(changes()>100);
        draw(code,day,UINT_MAX,UINT_MAX,UINT32_MAX);
        draw(code,day,0,0,368);
        assert(changes()==0);
    }
    draw(61,true,1,8,7014);
    memcpy(previous,frame,sizeof previous);
    draw(61,true,50,8,7014);
    assert(changes()>1000);
    draw(61,true,1,50,7014);
    assert(changes()>1000);
    draw(95,false,UINT_MAX,UINT_MAX,UINT32_MAX);
    memcpy(previous,frame,sizeof previous);
    draw(95,false,54,120,UINT32_MAX);
    assert(changes()==0);
    puts("sky175: 480x480 RGB565, day/night, animated WMO scenes and bounds OK");
    return 0;
}
