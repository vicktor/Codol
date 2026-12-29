#include "frame_stats.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { SIDE=480, N=SIDE*SIDE, WORDS=32*28 };
static uint16_t screen[N], reference[N], mouths[9][WORDS];

static bool same_rect(int x,int y,int other_y,int w,int h) {
    for(int row=0;row<h;row++)
        if(memcmp(screen+(y+row)*SIDE+x,reference+(other_y+row)*SIDE+x,w*2)) return false;
    return true;
}

static void test_layout(void) {
    static const enum pelusa_gesture gesture[MOODS]={
        PELUSA_DORMIR, PELUSA_SALUDAR, PELUSA_ACTIVAR, PELUSA_PENSAR,
        PELUSA_HABLAR, PELUSA_PREGUNTAR, PELUSA_DUDA
    };
    static const int dy[MOODS]={16,16,0,0,0,0,-16};
    for(int s=REST;s<MOODS;s++) {
        unsigned t=s==SPEAKING?0:450;
        face_draw(screen,s,t,0,2);
        face_draw_gesture(reference,gesture[s],t);
        assert(same_rect(150,150+dy[s],150,180,180));
    }
    assert(PELUSA_GESTURES==21);
    for(int g=0;g<PELUSA_GESTURES;g++) {
        face_draw_gesture(reference,g,0);
        bool moved=false;
        for(unsigned t=70;t<2000;t+=70) {
            face_draw_gesture(screen,g,t);
            if(!same_rect(150,150,150,180,180)) moved=true;
        }
        assert(moved);
    }
    face_draw(reference,REST,550,0,0);
    face_draw(screen,REST,1299,0,0);
    assert(same_rect(150,166,166,180,180));
    face_draw(screen,REST,1300,0,0);
    assert(!same_rect(150,166,166,180,180));
    face_draw(screen,REST,550+1400*100,0,0);
    assert(same_rect(150,166,166,180,180));
    /* Los bucles activos no deben repetir el saludo ni abrir los ojos. */
    face_draw(reference,LISTENING,870+360,50,0);
    face_draw(screen,LISTENING,870+360+1130*7,0,0);
    assert(same_rect(150,150,150,180,180));
    face_draw(reference,THINKING,240,0,0);
    face_draw(screen,THINKING,240+2000*17,0,0);
    assert(same_rect(150,150,150,180,180));
    face_draw_gesture(reference,PELUSA_PARPADEAR,120);
    const unsigned blinks[]={3200,3480+6400,10160+3200};
    for(unsigned i=0;i<3;i++) {
        face_draw(screen,READY,1220+blinks[i]+120,0,0);
        assert(same_rect(150,166,150,180,180));
    }
}

static void test_mouth(void) {
    face_draw(reference,SPEAKING,0,0,0);
    memcpy(screen,reference,sizeof screen);
    for(int i=0;i<9;i++) {
        face_draw_mouth(screen,i);
        for(int y=0;y<SIDE;y++) for(int x=0;x<SIDE;x++) {
            int k=y*SIDE+x;
            if(x>=224 && x<256 && y>=238 && y<266)
                mouths[i][(y-238)*32+x-224]=screen[k];
            else assert(reference[k]==screen[k]);
        }
        for(int j=0;j<i;j++) assert(memcmp(mouths[j],mouths[i],sizeof mouths[i]));
    }
    face_draw_mouth(screen,0);
    face_draw_mouth(screen,9);
    assert(!memcmp(reference,screen,sizeof screen));
    unsigned seen=0;
    for(unsigned t=0;t<2100;t+=30) {
        face_draw_gesture(screen,PELUSA_HABLAR,t);
        for(int id=0;id<9;id++) {
            face_draw_mouth(reference,id);
            if(same_rect(150,150,150,180,180)) seen|=1u<<id;
        }
    }
    assert(seen==511);
}

/* Cada actualización parcial debe producir exactamente el mismo resultado
 * que volver a dibujar desde cero, aun si el reloj se salta poses. */
static void test_incremental(void) {
    frame_stats_t stats={0};
    int64_t now=23456789123LL;
    unsigned count[4]={0};
    const enum codol_mood modes[]={LISTENING,SPEAKING,LISTENING,SPEAKING};
    for(unsigned pass=0;pass<4;pass++) {
        int64_t start=now;
        enum codol_mood mood=modes[pass];
        for(unsigned n=0;n<100;n++) {
            unsigned level=(n%14<7)?(100*n%107):0;
            enum face_damage changed=frame_render(&stats,screen,mood,now,level,0);
            assert((changed==FACE_FULL)==(n==0));
            assert(changed!=FACE_BODY || mood==LISTENING);
            assert(changed!=FACE_MOUTH || mood==SPEAKING);
            count[changed]++;
            face_draw(reference,mood,(uint32_t)((now-start)/1000),stats.level,0);
            assert(!memcmp(screen,reference,sizeof screen));
            frame_sample(&stats,now,now+6000,now+14000);
            now+=pass<2?33333:(n%9==4?312000:100000);
        }
    }
    assert(count[FACE_FULL]==4 && count[FACE_BODY]>=6 && count[FACE_MOUTH]>30 && count[FACE_HALO]>150);
}

/* El halo conserva su nivel aunque cambie la vocal. Un visema estable
 * no debe volver a enviarse a la pantalla de la BOX. */
static void test_spoken(void) {
    frame_stats_t stats={0};
    for(unsigned i=0;i<36;i++) {
        unsigned mouth=i/2%9;
        int64_t t=16000000+33333LL*i;
        enum face_damage changed=frame_render_with_mouth(&stats,screen,SPEAKING,t,65,0,mouth);
        assert(changed==(i==0?FACE_FULL:i%2?FACE_HALO:FACE_MOUTH));
        face_draw(reference,SPEAKING,(uint32_t)((t-stats.origin)/1000),65,0);
        face_draw_mouth(reference,mouth);
        assert(!memcmp(reference,screen,sizeof screen));
        frame_sample(&stats,t,t+1000,t+10000);
    }
}

int main(void) {
    test_spoken();
    test_layout();
    test_mouth();
    test_incremental();
    puts("Pelusa. Posiciones, gestos, sueño, 9 bocas y 400 cuadros completos o parciales idénticos.");
    return 0;
}
