#include "frame_stats.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

enum { SIDE = 480, R = SIDE/2, RIM = R-60, N = SIDE*SIDE };
static uint16_t frame[N+2*SIDE], *const pixels = frame+SIDE;
typedef struct { uint64_t light, spread; unsigned changed; } stats_t;

static stats_t render(enum codol_mood mood, uint32_t ms, unsigned energy,
                      const uint16_t *previous) {
    const int clear = mood == LEARNING ? 115 : CODOL_FACE_CONTENT_RADIUS;
    for (int i=0; i<SIDE; ++i) frame[i] = pixels[N+i] = 0xa55a;
    face_draw(pixels, mood, ms, energy, 2);
    for (int i=0; i<SIDE; ++i) assert(frame[i] == 0xa55a && pixels[N+i] == 0xa55a);
    stats_t result = {0};
    for (int y=0; y<SIDE; ++y) for (int x=0; x<SIDE; ++x) {
        int r2 = (x-R)*(x-R) + (y-R)*(y-R);
        uint16_t p = pixels[y*SIDE+x];
        if (r2 <= clear*clear || r2 > R*R) assert(p == 0);
        if (r2 < RIM*RIM || r2 > R*R) continue;
        unsigned light = 2*(p>>11) + ((p>>5)&63) + 2*(p&31);
        result.light += light;
        result.spread += light*(R*R-r2);
        if (previous && p != previous[y*SIDE+x]) ++result.changed;
    }
    return result;
}

static void test_frames(void) {
    frame_stats_t stats={0};
    const int centre=R*SIDE+R;
    int64_t t=5000000000LL;
    frame_render(&stats,pixels,LISTENING,t,0,0);
    assert(!frame_sample(&stats,t,t+10000,t+18000));
    pixels[centre]=0xbabe;
    for(int i=1;i<=34;i++) {
        t+=60000;
        frame_render(&stats,pixels,LISTENING,t,i==1?100:0,0);
        if(i==1) assert(stats.level>70 && stats.level<100);
        assert(pixels[centre]==0xbabe);
        unsigned fps10=frame_sample(&stats,t,t+10000,t+18000);
        if(i==1) assert(stats.render==10000 && stats.submit==8000 && stats.peak==18000);
        assert(fps10==(i<34?0:167));
    }
    assert(!stats.count && !stats.level);
    t+=60000;
    frame_render(&stats,pixels,SPEAKING,t,200,0);
    assert(!pixels[centre] && stats.level==100 && !stats.window);
    assert(!frame_sample(&stats,t,t+10000,t+18000));
    frame_render(&stats,pixels,SPEAKING,t+2000000,0,0);
    assert(!stats.window && !stats.level);
    assert(frame_interval(LISTENING,30)==60 && frame_interval(LEARNING,45)==90);
    assert(frame_interval(READY,30)==100);
}

int main(void) {
    test_frames();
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
    puts("Halo de voz. Centro libre, límites, animación y respuesta al volumen verificados.");
    return 0;
}
