#pragma once
#include "prefs175.h"
/* The web panel runs in a dedicated USB-only boot, before opening audio.
 * Returning to the normal assistant always destroys the Wi-Fi session. */
void portal175_request(void);
bool portal175_requested(void);
void portal175_run(nvs_handle_t nv,prefs175_t prefs);
