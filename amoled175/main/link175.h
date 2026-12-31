#pragma once
#include "wire02.h"

enum link175 { LINK_OFF, LINK_PAIR, LINK_CHECK, LINK_READY, LINK_LOST };
enum link175 link175_state(void);
uint32_t link175_digits(void);
bool link175_open(void);
void link175_close(void);
bool link175_take(delivery175_t *out);
void link175_publish(const uint8_t metrics[20],options02_t active);
void link175_event(uint8_t event);
void link175_reply(uint32_t id,const char *text);

