#include "frame_stats.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { SIDE = 480, R = SIDE/2, RIM = R-60, N = SIDE*SIDE };
static uint16_t frame[N+2*SIDE], *const pixels = frame+SIDE;
typedef struct { uint64_t light, spread; unsigned changed; } stats_t;

static stats_t render(enum codol_mood mood, uint32_t ms, unsigned energy,
                      const uint16_t *previous) {
    unsigned sprite=0;
    for (int i=0; i<SIDE; ++i) frame[i] = pixels[N+i] = 0xa55a;
    face_draw(pixels, mood, ms, energy, 2);
    for (int i=0; i<SIDE; ++i) assert(frame[i] == 0xa55a && pixels[N+i] == 0xa55a);
    stats_t result = {0};
    for (int y=0; y<SIDE; ++y) for (int x=0; x<SIDE; ++x) {
        int r2 = (x-R)*(x-R) + (y-R)*(y-R);
        uint16_t p = pixels[y*SIDE+x];
        if (r2 > R*R) assert(p == 0);
        if(x>=150 && x<330 && y>=150 && y<330) sprite+=p!=0;
        else if(mood!=LEARNING && r2<=CODOL_FACE_CONTENT_RADIUS*CODOL_FACE_CONTENT_RADIUS)
            assert(p==0);
        if (r2 < RIM*RIM || r2 > R*R) continue;
        unsigned light = 2*(p>>11) + ((p>>5)&63) + 2*(p&31);
        result.light += light;
        result.spread += light*(R*R-r2);
        if (previous && p != previous[y*SIDE+x]) ++result.changed;
    }
    assert(sprite>14500 && sprite<25000);
    return result;
}

static void test_frames(void) {
    frame_stats_t stats={0};
    const int marker=R*SIDE+R-112;
    int64_t t=5000000000LL;
    frame_render(&stats,pixels,LISTENING,t,0,0);
    assert(!frame_sample(&stats,t,t+10000,t+18000));
    pixels[marker]=0xbabe;
    for(int i=1;i<=34;i++) {
        t+=60000;
        frame_render(&stats,pixels,LISTENING,t,i==1?100:0,0);
        if(i==1) assert(stats.level>70 && stats.level<100);
        assert(pixels[marker]==0xbabe);
        unsigned fps10=frame_sample(&stats,t,t+10000,t+18000);
        if(i==1) assert(stats.render==10000 && stats.submit==8000 && stats.peak==18000);
        assert(fps10==(i<34?0:167));
    }
    assert(!stats.count && !stats.level);
    t+=60000;
    frame_render(&stats,pixels,SPEAKING,t,200,0);
    assert(!pixels[marker] && stats.level==100 && !stats.window);
    assert(!frame_sample(&stats,t,t+10000,t+18000));
    frame_render(&stats,pixels,SPEAKING,t+2000000,0,0);
    assert(!stats.window && !stats.level);
    frame_sample(&stats,t+2000000,t+2010000,t+2018000);
    frame_schedule(&stats,false);
    assert(stats.fast && stats.deadline==t+2033333);
    assert(!frame_render(&stats,pixels,READY,t+2034000,0,0));
    assert(!stats.fast && !stats.window && !stats.deadline);
    assert(!frame_render(&stats,pixels,LISTENING,t+2134000,0,0));
    frame_sample(&stats,t+2134000,t+2144000,t+2152000);
    assert(frame_render(&stats,pixels,LISTENING,t+2167000,100,0));
    assert(stats.level==67);
}

/* Simula el temporizador y el tick de 1 ms, no el rendimiento del chip. */
static void test_pacing(enum codol_mood mood) {
    const int64_t epoch=6000000000LL;
    int64_t start=epoch;
    frame_stats_t s={.mood=mood};
    unsigned reports=0;
    for(unsigned n=0;n<301;n++) {
        assert(start>=epoch+n*33333LL && start<epoch+n*33333LL+1000);
        s.started=start;
        int64_t drawn=start+9000+(n%7)*997;
        int64_t done=drawn+6500;
        unsigned fps10=frame_sample(&s,start,drawn,done);
        if(fps10) {
            assert(fps10>=298 && fps10<=302);
            ++reports;
        }
        frame_schedule(&s,true);
        assert(s.fast && s.deadline==epoch+(n+1)*33333LL);
        start=done+1000*frame_wait_ms(&s,done);
    }
    assert(reports>=4);
    /* Mantener la cadencia entre sílabas, bajar en pausas y volver
     * al ritmo activo sin recuperar plazos viejos. */
    for(unsigned n=0;n<12;n++) {
        s.started=start;
        frame_sample(&s,start,start+4000,start+7000);
        frame_schedule(&s,false);
        if(n<6) assert(s.fast);
        if(n>=7) assert(!s.fast);
        start=s.deadline;
    }
    assert(start-s.started==100000);
    s.started=start;
    frame_sample(&s,start,start+4000,start+7000);
    frame_schedule(&s,true);
    assert(s.fast && s.deadline-start==33333);
    /* Con 40 ms de trabajo se dejan 10 ms de descanso. */
    start=s.deadline;
    s.started=start;
    frame_sample(&s,start,start+30000,start+40000);
    frame_schedule(&s,true);
    assert(s.deadline-start==50000);
    assert(frame_wait_ms(&s,start+40000)==10 && frame_wait_ms(&s,start+70000)==1);
    /* Un cambio de estado borra plazos, nivel y contadores. */
    assert(!frame_render(&s,pixels,REST,start+50000,0,0));
    assert(!s.fast && !s.voiced_count && !s.deadline && !s.level);
    frame_sample(&s,s.started,s.started+8000,s.started+20000);
    frame_schedule(&s,false);
    assert(s.deadline-s.started==150000);
}

int main(void) {
    test_frames();
    test_pacing(LISTENING);
    test_pacing(SPEAKING);
    puts("Reloj simulado. 30 fps en voz, 10 en pausa y freno por sobrecarga verificados.");
    static const enum codol_mood modes[] = {LISTENING, SPEAKING, LEARNING};
    enum { COUNT = sizeof modes/sizeof modes[0] };
    static uint16_t snapshots[COUNT][N];
    for (int i=0; i<COUNT; ++i) {
        stats_t quiet = render(modes[i], 1200, 0, NULL);
        stats_t loud = render(modes[i], 1200, 100, NULL);
        assert(loud.light > quiet.light);
        /* More light must also reach inward. Compare weighted depth using r². */
        assert(!quiet.light || loud.spread*quiet.light > quiet.spread*loud.light);
        memcpy(snapshots[i], pixels, sizeof snapshots[i]);
        for (int j=0; j<i; ++j) assert(memcmp(snapshots[j], pixels, sizeof snapshots[i]));
        stats_t later = render(modes[i], 1890, 100, snapshots[i]);
        assert(later.changed);
    }
    /* A second pass must replace the previous glow without clearing a
     * widget in the centre or touching the corners outside the panel. */
    uint16_t *before = snapshots[0];
    memset(before, 0x5a, sizeof snapshots[0]);
    face_draw_halo(before, SPEAKING, 1024, 100);
    face_draw_halo(before, LISTENING, 1250, 0);
    render(LISTENING, 1250, 0, NULL);
    const int safe = CODOL_FACE_CONTENT_RADIUS;
    for (int y=0; y<SIDE; ++y) for (int x=0; x<SIDE; ++x) {
        int r2 = (x-R)*(x-R) + (y-R)*(y-R);
        int i = y*SIDE+x;
        assert(before[i] == (r2 <= safe*safe || r2 > R*R ? 0x5a5a : pixels[i]));
    }
    puts("Halo de voz. Mascota, límites, composición y respuesta al volumen verificados.");
    return 0;
}
