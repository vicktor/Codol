#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "panel.h"
#include "frame_stats.h"
#include "caption.h"

static uint16_t src[480*480], pixels[SIDE*SIDE];
static bool touched[SIDE*SIDE];

/* Model the panel RAM, including pixels retained between partial updates. */
static unsigned transfer(enum face_damage damage) {
    uint16_t dma[SIDE*LINES];
    unsigned count=panel_window_count(damage), sent=0;
    memset(touched,0,sizeof touched);
    for(unsigned i=0;i<count;++i) {
        panel_window_t r=panel_window(i,damage);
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

static bool inside(int x,int y,int x0,int y0,int w,int h) {
    return x>=x0 && x<x0+w && y>=y0 && y<y0+h;
}

static void check_frame(enum face_damage damage) {
    for(int y=0;y<SIDE;++y) for(int x=0;x<SIDE;++x) {
        int col=(int)((x+0.5)*480/SIDE),row=(int)((y+0.5)*480/SIDE);
        int r2=(col-240)*(col-240)+(row-240)*(row-240);
        int i=y*SIDE+x;
        uint16_t c=src[row*480+col];
        bool halo=r2>CODOL_FACE_CONTENT_RADIUS*CODOL_FACE_CONTENT_RADIUS && r2<=240*240;
        bool label=inside(col,row,160,407,161,21);
        bool body=inside(col,row,PELUSA_X,PELUSA_Y,PELUSA_SIZE,PELUSA_SIZE);
        bool mouth=inside(col,row,PELUSA_MOUTH_X,PELUSA_MOUTH_Y,PELUSA_MOUTH_W,PELUSA_MOUTH_H);
        if(damage==FACE_FULL || halo || label ||
           (damage==FACE_BODY && body) || (damage==FACE_MOUTH && mouth)) assert(touched[i]);
        if(damage==FACE_HALO && body) assert(!touched[i]);
        assert(pixels[i]==(uint16_t)((c>>8)|(c<<8)));
    }
}

/* Exercise the same state transitions as the display task. A fresh complete
 * render serves as the reference for each incremental frame, including text. */
static void voice_frames(bool online) {
    static uint16_t full[480*480];
    frame_stats_t stats={0};
    unsigned hits[FACE_BODY+1]={0};
    int64_t start=1000000;
    for(int mode=0;mode<2;mode++) {
        enum codol_mood mood=mode?SPEAKING:LISTENING;
        for(int i=0;i<64;i++,start+=33333) {
            unsigned energy=(i%16<5)?0:(i%16<11?100:24);
            enum face_damage damage=frame_render(&stats,src,mood,start,energy,2);
            assert((i==0)==(damage==FACE_FULL));
            hits[damage]++;
            caption(src,mood,online);
            face_draw(full,mood,(uint32_t)((start-stats.origin)/1000),stats.level,2);
            caption(full,mood,online);
            assert(!memcmp(full,src,sizeof full));
            transfer(damage);
            check_frame(damage);
            frame_sample(&stats,start,start+2000,start+11000);
        }
    }
    assert(hits[FACE_FULL]==2 && hits[FACE_HALO] && hits[FACE_BODY] && hits[FACE_MOUTH]);
    for(unsigned i=0;i<PELUSA_MOUTHS;i++) {
        face_draw_mouth(src,i);
        transfer(FACE_MOUTH);
        check_frame(FACE_MOUTH);
    }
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
    assert(transfer(FACE_FULL)==SIDE*SIDE);
    check_frame(FACE_FULL);
    unsigned halo=transfer(FACE_HALO);
    assert(halo==63168);
    check_frame(FACE_HALO);
    unsigned mouth=transfer(FACE_MOUTH);
    assert(mouth==halo+24*22);
    check_frame(FACE_MOUTH);
    unsigned body=transfer(FACE_BODY);
    assert(body==halo+144*136 && panel_window_count(FACE_BODY)<FULL_WINDOWS);
    check_frame(FACE_BODY);
    for(int s=0;s<MOODS;++s) for(int net=0;net<=1;++net) {
        face_draw(src,s,500,40,2);
        caption(src,s,net);
        assert(transfer(FACE_FULL)==SIDE*SIDE);
        check_frame(FACE_FULL);
        int letters=0;
        for(int i=0;i<SIDE*SIDE;i++) if(pixels[i]==0xfcce) ++letters;
        assert(letters>40);
    }
    voice_frames(false);
    voice_frames(true);
    printf("BOX. Halo %u, con boca %u, con cuerpo %u, cuadro completo %d píxeles.\n",
           halo,mouth,body,SIDE*SIDE);
    puts("Dos paneles, siete expresiones, nueve bocas y ambos modos de voz verificados.");
    return 0;
}
