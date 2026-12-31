#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    char magic[8], ssid[33], password[64], url[192], token[129];
    uint8_t crc[4];
} settings175_t;
extern settings175_t settings175;
extern char auth175[136];
bool settings175_network(const settings175_t *s);
bool settings175_valid(const settings175_t *s);
bool settings175_load(void);

#ifdef ESP_PLATFORM
#include "nvs.h"
esp_err_t settings175_override(nvs_handle_t nv,const uint8_t *wifi);
#endif
