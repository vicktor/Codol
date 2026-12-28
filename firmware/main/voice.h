#pragma once
#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
esp_err_t voice_query(const int16_t *input, size_t frames, int16_t *output, size_t *capacity_frames);
