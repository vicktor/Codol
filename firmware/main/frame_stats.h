#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "face.h"
#ifdef ESP_PLATFORM
#include "esp_log.h"
#endif

/* Estado por lienzo. El dueño del búfer también es dueño de estas medidas. */
typedef struct {
    enum codol_mood mood;
    unsigned level, count;
    int64_t previous, window, render, submit, peak;
} frame_stats_t;

static inline void frame_render(frame_stats_t *s, uint16_t *pixels, enum codol_mood mood,
                                int64_t start, unsigned energy, int takes) {
    if(energy>100) energy=100;
    bool same=s->previous && s->mood==mood && start-s->previous<1000000;
    if(!same) *s=(frame_stats_t){.mood=mood,.level=energy};
    /* Ataque rápido y caída gradual a unos 60 ms por cuadro. */
    else if(energy>s->level) s->level=(7*energy+s->level+7)/8;
    else s->level=(3*energy+4*s->level)/7;
    uint32_t ms=(uint32_t)(start/1000);
    if(same && (mood==LISTENING || mood==SPEAKING))
        face_draw_halo(pixels,mood,ms,s->level);
    else face_draw(pixels,mood,ms,s->level,takes);
}

/* El primer cuadro fija el origen. Las pausas entre entregas cuentan
 * para los fps, pero no para el coste de dibujar ni el del controlador. */
static inline unsigned frame_sample(frame_stats_t *s, int64_t start, int64_t drawn, int64_t end) {
    s->previous=end;
    if(s->mood!=LISTENING && s->mood!=SPEAKING && s->mood!=LEARNING) return 0;
    if(!s->window) { s->window=end; return 0; }
    s->render+=drawn-start;
    s->submit+=end-drawn;
    if(end-start>s->peak) s->peak=end-start;
    s->count++;
    int64_t elapsed=end-s->window;
    if(elapsed<2000000) return 0;
    unsigned fps10=(unsigned)((s->count*10000000LL+elapsed/2)/elapsed);
#ifdef ESP_PLATFORM
    ESP_LOGI("halo","estado=%d fps=%u.%u dibujo_us=%lu entrega_us=%lu max_us=%lu",
             (int)s->mood,fps10/10,fps10%10,(unsigned long)(s->render/s->count),
             (unsigned long)(s->submit/s->count),(unsigned long)s->peak);
#endif
    s->window=end;
    s->count=0;
    s->render=s->submit=s->peak=0;
    return fps10;
}

static inline uint32_t frame_interval(enum codol_mood mood, uint32_t cost_ms) {
    if(mood!=LISTENING && mood!=LEARNING) return 100;
    return cost_ms>30 ? 2*cost_ms : 60;
}
