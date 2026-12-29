#pragma once
#include <stdbool.h>
#include "face.h"
#include "driver/i2c_master.h"

i2c_master_bus_handle_t box_bus(void);
esp_err_t box_init(void);
/* Pass the damage returned by frame_render for this framebuffer. */
esp_err_t box_draw(const uint16_t *src, bool resting, enum face_damage damage);
esp_err_t box_touch(bool *active);
unsigned box_volume(void);
