#pragma once
#include <stdint.h>
enum codol_mood { REST, READY, LISTENING, THINKING, SPEAKING, LEARNING, FAILURE, MOODS };
/* Output in native little endian RGB565, 480 x 480. Energy 0..100. */
void face_draw(uint16_t *pixels, enum codol_mood mood, uint32_t ms, unsigned energy, int takes);
