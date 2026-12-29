#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/* Only the app task controls power, amplifier and touch. */
esp_err_t codol_display_init(void);
esp_err_t codol_amp_enable(bool enabled);
esp_err_t codol_display_power(bool enabled);
/* Borrowed by the sole renderer while powered. Never free or cache across power cycles. */
uint16_t *codol_display_buffer(void);
esp_err_t codol_display_draw(const uint16_t *pixels);
bool codol_touch(uint16_t *x,uint16_t *y);
