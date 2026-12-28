#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "panel.h"
#include "caption.h"

static uint16_t src[480*480], pixels[SIDE*SIDE];
static void registers(uint8_t id,unsigned expected) {
    size_t bytes;
    const uint8_t *p=panel_lookup((uint8_t[]){0,id,127,127},&bytes);
    assert(p);
    unsigned count=0,wait=0;
    while(bytes) {
        assert(bytes>=3 && 3u+p[1]<=bytes);
        wait+=p[2];
        if(bytes==3u+p[1]) assert(p[0]==0x29);
        bytes-=3+p[1];
        p+=3+p[1];
        ++count;
    }
    assert(count==expected && wait>=120);
}
int main(void) {
    size_t bytes=77;
    assert(!panel_lookup((uint8_t[]){255,255,255,255},&bytes) && !bytes);
    assert(!panel_lookup((uint8_t[]){0,0,127,127},&bytes) && !bytes);
    registers(127,181);
    registers(2,184);
    assert(SIDE%LINES==0);
    for(int i=0;i<480*480;++i) src[i]=(uint16_t)i;
    for(int y=0;y<SIDE;y+=LINES) stripe(pixels+y*SIDE,src,y);
    for(int y=0;y<SIDE;++y) for(int x=0;x<SIDE;++x) {
        int col=(int)((x+0.5)*480/SIDE),row=(int)((y+0.5)*480/SIDE);
        uint16_t c=src[row*480+col];
        assert(pixels[y*SIDE+x]==(uint16_t)((c>>8)|(c<<8)));
    }
    for(int s=0;s<MOODS;++s) for(int net=0;net<=1;++net) {
        face_draw(src,s,500,40,2);
        caption(src,s,net);
        for(int y=0;y<SIDE;y+=LINES) stripe(pixels+y*SIDE,src,y);
        int letters=0;
        for(int i=0;i<SIDE*SIDE;i++) if(pixels[i]==0xfcce) ++letters;
        assert(letters>40);
    }
    puts("Dos paneles, 129600 píxeles, siete expresiones y ambos modos de voz verificados.");
    return 0;
}
