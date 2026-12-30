#pragma once
#include "companion175.h"

enum link175 { LINK_OFF, LINK_PAIR, LINK_CHECK, LINK_READY, LINK_LOST };
enum link175 link175_state(void);
uint32_t link175_digits(void);
bool link175_open(void);
void link175_close(void);
bool link175_take(delivery175_t *out);

