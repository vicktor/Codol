/* Adapted from figOS components/figos/{core/board,sys/os}.c
 * Copyright 2026 The figOS Authors. Apache-2.0, see ../third_party/figos.
 * Còdol uses synchronous transfers, 2/3 refreshes in voice, and a timed
 * fallback outside voice or when the signal is missing. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t last, edges, period;
} refresh175_t;

typedef struct {
    uint32_t edge;
    unsigned stride, over, fit;
} pace175_t;

/* Called from GPIO13. Unsigned time works across the microsecond wrap. */
static inline void refresh175_edge(refresh175_t *r,uint32_t us) {
    uint32_t d=us-r->last;
    if(r->edges && d>12000 && d<25000)
        r->period=r->period?(r->period*15+d)/16:d;
    r->last=us;
    r->edges++;
}

static inline bool refresh175_fresh(refresh175_t r,uint32_t now) {
    return r.period && now-r.last<3*r.period;
}

/* Return the next edge to wait for. Never try to catch up with a burst.
 * The 1.5 ms margin covers the scheduling delay. Preserve Còdol's 20 %
 * CPU headroom, since drawing and sending share a single task. */
static inline uint32_t pace175_next(pace175_t *p,refresh175_t r,uint32_t work) {
    uint32_t need=work+work/4;
    if(need<work+1500) need=work+1500;
    /* A TE estimate just under 16.67 ms must not force a 20 fps cap. */
    unsigned min_stride=r.period>=16300?2:3;
    unsigned k=(need+r.period-1)/r.period;
    if(k<min_stride) k=min_stride;
    if(k>3) k=3;
    if(!p->stride) {
        *p=(pace175_t){.stride=min_stride,.edge=r.edges+1};
        return p->edge;
    }
    if(k>p->stride) {
        p->fit=0;
        if(++p->over>=2) { p->stride=k; p->over=0; }
    } else if(k<p->stride) {
        p->over=0;
        if(++p->fit>=3) { p->stride--; p->fit=0; }
    } else p->over=p->fit=0;
    uint32_t target=p->edge+p->stride;
    if((int32_t)(target-r.edges)<=0) target=r.edges+1;
    p->edge=target;
    return target;
}
