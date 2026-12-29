#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "esp_err.h"
#include "esp_ota_ops.h"

/* One owner at a time. Serialize calls including cancel and version.
 * The size covers the 64-byte signature followed by codol_175.bin.
 * An interrupted request must call cancel. Only install changes boot. */
esp_err_t ota175_begin(size_t total);
esp_err_t ota175_write(const uint8_t *buf,size_t len);
esp_err_t ota175_finish(void);
const char *ota175_version(void);
esp_err_t ota175_install(void);
void ota175_cancel(void);

/* Confirm only after the new image passes on-device startup diagnostics. */
bool ota175_trial(void);
esp_err_t ota175_confirm_boot(void);
