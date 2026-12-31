#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_err.h"
#include "face.h"

#define PANEL175_INT GPIO_NUM_11

/* Initialize touch first, even on a battery boot that skips video.
 * One owner per device. The I2C bus belongs to the power layer. */
esp_err_t panel175_touch_init(i2c_master_bus_handle_t bus);
esp_err_t panel175_touch(bool *active);
esp_err_t panel175_point(bool *active,int *x,int *y);
esp_err_t panel175_init(i2c_master_bus_handle_t bus);
void panel175_refresh_init(void);
bool panel175_wait_voice(bool active,uint32_t work_us);
/* Synchronous. Source may be reused on return. */
esp_err_t panel175_draw(const uint16_t *src, enum face_damage damage);
/* After stopping the rendering task. Does not power down touch. */
esp_err_t panel175_sleep(void);
esp_err_t panel175_brightness(unsigned percent);
