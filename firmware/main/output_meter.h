#pragma once
#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include "viseme.h"

/* Seguimiento de la salida I2S. Un productor (callback TX) y un lector
 * (pantalla). Se conserva una ventana de 50 ms de los últimos 128 ms.
 * El callback solo copia el primer canal y calcula su nivel en enteros. */
enum { METER_PAIRS=1024, METER_WINDOW=800 };
typedef struct {
    atomic_uint pairs[METER_PAIRS];
    atomic_uint end;
    atomic_uint level;
    atomic_uint enabled;
} output_meter_t;

static inline void output_meter_start(output_meter_t *m) {
    atomic_store(&m->level,0);
    atomic_store(&m->enabled,1);
}

static inline void output_meter_stop(output_meter_t *m) {
    atomic_store(&m->enabled,0);
    atomic_store(&m->level,0);
    /* Al terminar la reproducción se descarta también la historia de voz.
     * El índice pertenece al productor y puede dar vueltas. */
    for(unsigned i=0;i<METER_PAIRS;i++) atomic_store_explicit(&m->pairs[i],0,memory_order_relaxed);
}

/* p apunta al primer byte significativo de los 16 de cada muestra.
 * En la A2, 1 byte de relleno y 2 de audio por canal. En BOX, 2 de audio.
 * n es par en ambos controladores. El audio de salida se atenuó 4 veces. */
static inline __attribute__((always_inline)) void output_meter_push(
        output_meter_t *m,const uint8_t *bytes,unsigned n,unsigned stride,unsigned scale) {
    if(!atomic_load_explicit(&m->enabled,memory_order_relaxed)) return;
    unsigned end=atomic_load_explicit(&m->end,memory_order_relaxed),sum=0;
    for(unsigned i=0;i<n;i+=2) {
        const uint8_t *p=bytes+i*stride;
        int a=(int16_t)(p[0] | ((unsigned)p[1]<<8));
        int b=(int16_t)(p[stride] | ((unsigned)p[stride+1]<<8));
        sum+=(a<0?-a:a)+(b<0?-b:b);
        uint32_t samples=(uint16_t)(4*a) | ((uint32_t)(uint16_t)(4*b)<<16);
        atomic_store_explicit(&m->pairs[end++ & (METER_PAIRS-1)],samples,memory_order_relaxed);
    }
    atomic_store_explicit(&m->end,end,memory_order_release);
    unsigned level=sum/(n*scale);
    atomic_store_explicit(&m->level,level>100?100:level,memory_order_relaxed);
}

static inline unsigned output_meter_level(const output_meter_t *m) {
    return atomic_load(&m->enabled)?atomic_load(&m->level):0;
}

/* Solo desde la tarea de pantalla. No se toca la memoria de DMA desde aquí. */
static inline unsigned output_meter_mouth(const output_meter_t *m) {
    if(!atomic_load(&m->enabled)) return 0;
    unsigned end=atomic_load_explicit(&m->end,memory_order_acquire);
    int16_t window[METER_WINDOW];
    for(unsigned i=0;i<METER_WINDOW/2;i++) {
        unsigned idx=(end-METER_WINDOW/2+i)&(METER_PAIRS-1);
        unsigned pair=atomic_load_explicit(&m->pairs[idx],memory_order_relaxed);
        window[2*i]=(int16_t)pair;
        window[2*i+1]=(int16_t)(pair>>16);
    }
    if(!atomic_load(&m->enabled) ||
       atomic_load_explicit(&m->end,memory_order_acquire)-end>METER_PAIRS-METER_WINDOW/2) return 0;
    return codol_viseme(window,METER_WINDOW);
}
