#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Fills a native RGB565 480x480 frame for panel175. code is WMO, rain10
 * is tenths of a mm over 15 minutes, wind is km/h and ms is scene time.
 * Call only on the animation task while the weather card is visible. */
void sky175_draw(uint16_t *pixels, unsigned code, bool day, unsigned rain10,
                 unsigned wind, uint32_t ms);
