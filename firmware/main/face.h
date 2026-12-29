#pragma once
#include <stdint.h>
enum codol_mood { REST, READY, LISTENING, THINKING, SPEAKING, LEARNING, FAILURE, MOODS };
/* The halo pass is composable. Preserve the pixels in this centred disk
 * and outside the circular screen. Both drawing calls use one display task. */
enum { CODOL_FACE_CONTENT_RADIUS = 172 };
void face_draw_halo(uint16_t *pixels, enum codol_mood mood, uint32_t ms, unsigned energy);

/* Output in native little endian RGB565, 480 x 480. Energy 0..100. */
void face_draw(uint16_t *pixels, enum codol_mood mood, uint32_t ms, unsigned energy, int takes);
