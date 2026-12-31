#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifndef QMI175_HOST_TEST
#include "driver/i2c_master.h"
#include "esp_err.h"
#endif

/* Waveshare ESP32-S3-Touch-AMOLED-1.75C. Use one task and the shared
 * power175_bus(). Init only identifies the device, preserving motion events
 * while the ESP32 restarts from deep sleep. */
esp_err_t qmi175_init(i2c_master_bus_handle_t bus);

/* Accelerometer only, ±8 g at 128 Hz. Waits for startup (~30 ms)
 * plus the previous sensor mode to stop (~182 ms when leaving WoM).
 * Screen tilt in mg: +X right, +Y down, +Z face up. */
esp_err_t qmi175_active(void);
esp_err_t qmi175_read(int *x,int *y,int *z);

/* Arm once before sleeping. INT1 (GPIO21) idles high and toggles per
 * event. On GPIO or timer wake use init + pending. Reading pending consumes
 * the latched event and restores INT1 high without disarming WoM.
 * ESP_ERR_INVALID_STATE indicates lost configuration. */
esp_err_t qmi175_arm(void);
esp_err_t qmi175_pending(bool *moved);

/* Disable all sampling and WoM, keeping the shared I2C bus usable. */
esp_err_t qmi175_off(void);
esp_err_t qmi175_gyro_test(int16_t *x,int16_t *y,int16_t *z);
