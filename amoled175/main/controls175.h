#pragma once
#include <stdint.h>
#include <stdbool.h>

/* The edge which woke the CPU is already a request. Disarm both inputs
 * until the line has been released continuously, even with a noisy contact. */
typedef struct {
    uint32_t last_active, down;
    bool ignore, held, boot;
} controls175_t;
enum key175 { NO_KEY, HOLDING, TAP, NEXT_POSE, ENROLL, CLEAR_PROFILE, WEB_PANEL };
static inline enum key175 controls175_feed(controls175_t *c,uint32_t now,
                        bool touch,bool boot,bool usb,bool ready) {
    bool active=touch || boot;
    if(c->ignore) {
        if(active) c->last_active=now;
        if(!active && now-c->last_active>=180) c->ignore=false;
        return NO_KEY;
    }
    if(active) {
        if(!c->held) { c->down=now; c->boot=boot && !touch; }
        c->held=true;
        return HOLDING;
    }
    if(!c->held) return NO_KEY;
    c->held=false;
    uint32_t duration=now-c->down;
    if(duration<15) return NO_KEY;
    /* A long BOOT hold never erases a profile. Only a long screen press
     * clears it. Enter maintenance on release, never while strapping GPIO0. */
    if(c->boot && usb && duration>=3000) return ready?WEB_PANEL:NO_KEY;
    if(usb && duration>=6500) return CLEAR_PROFILE;
    if(usb && duration>=1800) return ENROLL;
    if(usb && ready && c->boot) return NEXT_POSE;
    return TAP;
}
