#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* 480x480 RGB565. Scratch holds 240x240 pixels. Only the centre moves. */
void gravity175_draw(uint16_t *pixels,uint16_t *scratch,int tilt_x,int tilt_y);
#ifdef __cplusplus
}
#endif
