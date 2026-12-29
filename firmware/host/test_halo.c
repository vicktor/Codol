#include "face.h"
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

int main(void) {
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
