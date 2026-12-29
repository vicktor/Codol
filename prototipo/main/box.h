#pragma once
#include "driver/i2c_master.h"
i2c_master_bus_handle_t box_bus(void);
#include <stdbool.h>
esp_err_t box_init(void);
/* Only pass halo_only for consecutive frames of the same voice mode. */
esp_err_t box_draw(const uint16_t *src, bool resting, bool halo_only);
esp_err_t box_touch(bool *active);
unsigned box_volume(void);
