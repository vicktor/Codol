#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "panel.h"
#include "caption.h"

static uint16_t src[480*480], pixels[SIDE*SIDE];
static bool touched[SIDE*SIDE];

/* Model the panel RAM, including pixels retained between partial updates. */
static unsigned transfer(bool halo_only) {
    uint16_t dma[SIDE*LINES];
    unsigned count=halo_only?HALO_WINDOWS:FULL_WINDOWS, sent=0;
    memset(touched,0,sizeof touched);
    for(unsigned i=0;i<count;++i) {
        panel_window_t r=panel_window(i,halo_only);
        assert(r.w && r.h && r.x+r.w<=SIDE && r.y+r.h<=SIDE);
        assert(!(r.x%6) && !(r.w%6) && !(r.y%2) && !(r.h%2));
        assert(r.w*r.h<=SIDE*LINES);
        panel_pack(dma,src,r);
        sent+=r.w*r.h;
        for(int y=0;y<r.h;++y) for(int x=0;x<r.w;++x) {
            unsigned index=(r.y+y)*SIDE+r.x+x;
            assert(!touched[index]);
            touched[index]=true;
            pixels[index]=dma[y*r.w+x];
        }
    }
    return sent;
}

static void check_frame(bool halo_only) {
    for(int y=0;y<SIDE;++y) for(int x=0;x<SIDE;++x) {
        int col=(int)((x+0.5)*480/SIDE),row=(int)((y+0.5)*480/SIDE);
        int r2=(col-240)*(col-240)+(row-240)*(row-240);
        int i=y*SIDE+x;
        uint16_t c=src[row*480+col];
        if(!halo_only || (r2>CODOL_FACE_CONTENT_RADIUS*CODOL_FACE_CONTENT_RADIUS && r2<=240*240)
           || (row>=407 && row<428 && col>=160 && col<=320))
            assert(touched[i]);
        assert(pixels[i]==(uint16_t)((c>>8)|(c<<8)));
    }
    if(halo_only) assert(!touched[SIDE*SIDE/2+SIDE/2]);
}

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
    assert(transfer(false)==SIDE*SIDE);
    check_frame(false);
    unsigned partial=transfer(true);
    assert(partial==63168 && HALO_WINDOWS<FULL_WINDOWS);
    check_frame(true);
    for(int s=0;s<MOODS;++s) for(int net=0;net<=1;++net) {
        face_draw(src,s,500,40,2);
        caption(src,s,net);
        assert(transfer(false)==SIDE*SIDE);
        check_frame(false);
        int letters=0;
        for(int i=0;i<SIDE*SIDE;i++) if(pixels[i]==0xfcce) ++letters;
        assert(letters>40);
        if(s==LISTENING || s==SPEAKING) {
            for(unsigned i=0;i<8;i++) {
                face_draw_halo(src,s,900+i*151,i%2?0:100);
                caption(src,s,net);
                assert(transfer(true)==partial);
                check_frame(true);
            }
        }
    }
    printf("BOX. Halo de %u píxeles en %d ventanas frente a %d píxeles en %d ventanas.\n",
           partial,HALO_WINDOWS,SIDE*SIDE,FULL_WINDOWS);
    puts("Dos paneles, 129600 píxeles, siete expresiones y ambos modos de voz verificados.");
    return 0;
}
