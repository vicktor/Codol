#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "face.h"
#ifdef ESP_PLATFORM
#include "esp_log.h"
#endif

/* Un solo propietario a la vez. Todos los tiempos son microsegundos. */
typedef struct {
    enum codol_mood mood;
    unsigned level, count, voiced_count, mouth;
    int64_t previous, window, render, submit, peak, voiced_time;
    int64_t origin, started, deadline, hold_until;
    bool fast;
} frame_stats_t;

static inline bool frame_voice(enum codol_mood mood) {
    return mood==LISTENING || mood==SPEAKING;
}

static inline bool frame_continues(const frame_stats_t *s, enum codol_mood mood, int64_t start) {
    return s->previous && s->mood==mood && start>=s->previous && start-s->previous<1000000;
}

/* En cuadros consecutivos se puede usar directamente el búfer del LCD. */
static inline enum face_damage frame_render_with_mouth(frame_stats_t *s, uint16_t *pixels,
                                enum codol_mood mood, int64_t start, unsigned energy, int takes,
                                unsigned mouth) {
    if(energy>100) energy=100;
    bool same=frame_continues(s,mood,start);
    unsigned prev_level=s->level;
    if(!same) *s=(frame_stats_t){.mood=mood,.level=energy,.origin=start,.hold_until=start+240000};
    else if(start-s->started<45000) {
        /* Ataque y caída cercanos a los del Mac a 30 fps. */
        if(energy>s->level) s->level=(2*energy+s->level+2)/3;
        else s->level=(energy+3*s->level)/4;
    } else if(energy>s->level) s->level=(7*energy+s->level+7)/8;
    else s->level=(3*energy+4*s->level)/7;
    uint32_t prev_ms=same?(uint32_t)((s->started-s->origin)/1000):0;
    s->started=start;
    uint32_t ms=(uint32_t)((start-s->origin)/1000);
    if(mood==SPEAKING && mouth<PELUSA_MOUTHS) {
        unsigned previous=s->mouth;
        s->mouth=mouth;
        if(same) {
            face_draw_halo(pixels,mood,ms,s->level);
            if(previous==mouth) return FACE_HALO;
        } else face_draw(pixels,mood,ms,s->level,takes);
        face_draw_mouth(pixels,mouth);
        return same?FACE_MOUTH:FACE_FULL;
    }
    if(same && frame_voice(mood))
        return face_update_voice(pixels,mood,ms,s->level,prev_ms,prev_level);
    face_draw(pixels,mood,ms,s->level,takes);
    return FACE_FULL;
}

/* La simulación sin PCM conserva las cuatro aperturas de volumen. */
static inline enum face_damage frame_render(frame_stats_t *s, uint16_t *pixels,
                                enum codol_mood mood, int64_t start, unsigned energy, int takes) {
    return frame_render_with_mouth(s,pixels,mood,start,energy,takes,PELUSA_MOUTHS);
}

/* El primer cuadro fija el origen. Las pausas entre entregas cuentan
 * para los fps, pero no para el coste de dibujar ni el del controlador. */
static inline unsigned frame_sample(frame_stats_t *s, int64_t start, int64_t drawn, int64_t end) {
    int64_t interval=end-s->previous;
    s->previous=end;
    if(!frame_voice(s->mood) && s->mood!=LEARNING) return 0;
    if(!s->window) { s->window=end; return 0; }
    if(s->fast) { s->voiced_time+=interval; s->voiced_count++; }
    s->render+=drawn-start;
    s->submit+=end-drawn;
    if(end-start>s->peak) s->peak=end-start;
    s->count++;
    int64_t elapsed=end-s->window;
    if(elapsed<2000000) return 0;
    unsigned fps10=(unsigned)((s->count*10000000LL+elapsed/2)/elapsed);
#ifdef ESP_PLATFORM
    int64_t t=s->voiced_time;
    unsigned fast10=t>0?(unsigned)((s->voiced_count*10000000LL+t/2)/t):0;
    ESP_LOGI("halo","estado=%d fps=%u.%u fps_voz=%u.%u n_voz=%u dibujo_us=%lu entrega_us=%lu max_us=%lu",
             (int)s->mood,fps10/10,fps10%10,fast10/10,fast10%10,s->voiced_count,
             (unsigned long)(s->render/s->count),(unsigned long)(s->submit/s->count),
             (unsigned long)s->peak);
#endif
    s->window=end;
    s->count=s->voiced_count=0;
    s->render=s->submit=s->peak=s->voiced_time=0;
    return fps10;
}

/* Avanzar desde el plazo anterior, no desde el fin del trabajo. El reloj
 * absoluto absorbe el redondeo del tick. Nunca recuperar cuadros en ráfaga. */
static inline void frame_schedule(frame_stats_t *s, bool activity) {
    int64_t start=s->started;
    if(activity) s->hold_until=start+240000;
    bool fast=frame_voice(s->mood) && start<s->hold_until;
    int64_t period=fast?33333:100000;
    if(s->mood==REST) period=150000;
    if(s->mood==LEARNING) period=60000;
    if(s->mood==THINKING) period=80000;
    if(!s->deadline || s->fast!=fast) s->deadline=start;
    s->fast=fast;
    s->deadline+=period;
    /* Reservar al menos un 20 % del intervalo para otras tareas. */
    int64_t cost=s->previous-start;
    int64_t earliest=s->previous+cost/4;
    if(s->deadline<earliest) s->deadline=earliest;
}

static inline uint32_t frame_wait_ms(const frame_stats_t *s,int64_t now) {
    int64_t remaining=s->deadline-now;
    return remaining>0?(uint32_t)((remaining+999)/1000):1;
}
