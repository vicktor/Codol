#pragma once
#include "os175.h"

/* One numeric snapshot survives only the voluntary reboot into maintenance.
 * Capture from the main task immediately before portal175_request(). */
void report02_capture(const os175_t *o, uint32_t probes, uint32_t screen_wakes,
                      uint32_t sleep_seconds, uint32_t active_seconds);
void report02_load(bool maintenance);

/* Only for an authenticated request in the USB portal. */
bool report02_json(char *body, size_t capacity);
