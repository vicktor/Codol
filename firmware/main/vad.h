#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
enum { FRAME=320, PRE=6, WAKE_QUIET=30, WAKE_MAX_QUIET=38 };
typedef struct {
    int16_t ring[PRE][FRAME];
    unsigned index,used,hot,quiet,noise,energy,voiced;
    unsigned peak, floor_run, floor_low, floor_high;
    size_t size;
    bool active,hum;
} vad_t;
void vad_reset(vad_t *v);
/* Returns the number of captured samples at the end of one utterance. */
size_t vad_feed(vad_t *v, const int16_t *block, int16_t *capture, size_t capacity);
/* Wake phrase only. Allow a pause between two words and discard short clicks. */
size_t vad_feed_wake(vad_t *v, const int16_t *block, int16_t *capture, size_t capacity);
