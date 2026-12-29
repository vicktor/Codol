#pragma once
#include <stdbool.h>
#include "driver/i2c_master.h"
#include "esp_err.h"

/* Waveshare ESP32-S3-Touch-AMOLED-1.75C only. Call once per boot before
 * setting up the panel or codecs. The shared bus lives until reset. */
esp_err_t power175_init(void);
i2c_master_bus_handle_t power175_bus(void);

/* USB input in use, including a full battery. An I2C error is not a
 * battery-only reading: the caller must check the return value. */
esp_err_t power175_usb(bool *connected);
/* On demand only. AXP2101 estimate 0..100 or -1 if absent/unavailable.
 * Optional charging flag reports actual charge current direction. */
int power175_battery(bool *charging);

/* True for the GPIO11 wake pulse, including an aborted sleep transition. */
bool power175_woke_touch(void);
bool power175_woke_motion(void);
/* Key1 (BOOT) is active low. Key2 drives both AXP2101 PWRON and the
 * inverted SYS_OUT input. The wake flags survive a quick release. */
bool power175_woke_boot(void);
bool power175_woke_pwr(void); /* includes a cold power-on by Key2 */
bool power175_pwr_down(void);
/* The AXP2101 also acts on a four-second hold without CPU intervention.
 * If still running after this software request the caller must keep the
 * microphone closed and fall back to a safe standby. */
esp_err_t power175_shutdown(void);
/* Call only after programming the QMI8658. Does not affect touch/USB. */
void power175_arm_motion(bool enabled);

/* Stop workers and sleep the display and codecs first. Keep CST9217 running.
 * Deep sleep restarts the CPU. ESP_OK here means a last-second touch or USB
 * change: call esp_restart() to bring the stopped peripherals back up.
 * Check button wake flags as well as touch/motion before sleeping again. */
esp_err_t power175_sleep(void);
