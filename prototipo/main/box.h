#pragma once
#include "driver/i2c_master.h"
i2c_master_bus_handle_t box_bus(void);
#include <stdbool.h>
esp_err_t box_init(void);
esp_err_t box_draw(const uint16_t *src, bool resting);
esp_err_t box_touch(bool *active);
unsigned box_volume(void);
