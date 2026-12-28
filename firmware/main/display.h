#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/* Call on the application task only. The amplifier shares the I/O expander. */
esp_err_t codol_display_init(void);
esp_err_t codol_amp_enable(bool enabled);
esp_err_t codol_display_power(bool enabled);
esp_err_t codol_display_draw(const uint16_t *pixels);
bool codol_touch(uint16_t *x,uint16_t *y);
