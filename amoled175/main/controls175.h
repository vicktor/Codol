#pragma once
#include <stdint.h>
#include <stdbool.h>

/* The edge which woke the CPU is already a request. Disarm touch
 * until the line has been released continuously, even with a noisy contact. */
typedef struct {
    uint32_t last_active, down;
    bool ignore, held;
} controls175_t;
enum key175 { NO_KEY, HOLDING, TAP, ENROLL, CLEAR_PROFILE };
static inline enum key175 controls175_feed(controls175_t *c,uint32_t now,
                        bool active,bool usb) {
    if(c->ignore) {
        if(active) c->last_active=now;
        if(!active && now-c->last_active>=180) c->ignore=false;
        return NO_KEY;
    }
    if(active) {
        if(!c->held) c->down=now;
        c->held=true;
        return HOLDING;
    }
    if(!c->held) return NO_KEY;
    c->held=false;
    uint32_t duration=now-c->down;
    if(duration<15) return NO_KEY;
    if(usb && duration>=6500) return CLEAR_PROFILE;
    if(usb && duration>=1800) return ENROLL;
    return TAP;
}
