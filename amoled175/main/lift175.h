#pragma once
#include "modes175.h"
#include "motion175.h"

/* Single owner, shared by early boot and the audio/control loop. */
enum boot175 lift175_boot(motion175_t *m,bool usb,bool timer,bool touch,bool irq);
uint32_t lift175_sample(motion175_t *m);
/* Call once after the screen and audio stop, before power175_sleep(). */
void lift175_sleep(motion175_t *m);
void lift175_enable(bool enabled);
