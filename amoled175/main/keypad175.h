#pragma once
#include "buttons175.h"

/* Producer runs only while awake. It samples both side contacts even when
 * the UI, the codec or a network call is still starting. */
void keypad175_start(bool woke_pwr,bool woke_boot);
void keypad175_stop(void);
enum button175_event keypad175_next(void);
bool keypad175_busy(void);
