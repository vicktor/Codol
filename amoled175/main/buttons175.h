#pragma once
#include <stdbool.h>
#include <stdint.h>

/* Edge decoder shared by the 1.75C and AppKit. Times are unsigned so that
 * wraparound after 49 days does not turn a single tap into a long press. */
enum button175_event {
    BTN175_NONE=0, BTN175_WAKE=1, BTN175_MUTE=2, BTN175_OFF=3,
    BTN175_TALK=4, BTN175_SUMMARY=5, BTN175_PANEL=6, BTN175_GALLERY=7,
    BTN175_SKY=8, BTN175_PHONE=9
};
enum {
    BTN175_DEBOUNCE_MS=20, BTN175_DOUBLE_MS=350,
    BTN175_GALLERY_MS=1200, BTN175_PANEL_MS=3000, BTN175_OFF_MS=4000
};
typedef struct {
    uint32_t down_at, released_at;
    uint8_t held, pending;
    bool blocked;
} buttons175_t;

static inline bool buttons175_busy(const buttons175_t *b) {
    return b->held || b->pending || b->blocked;
}

static inline enum button175_event buttons175_feed(buttons175_t *b, uint32_t ms,
                                                   bool pwr_down, bool boot_down) {
    uint8_t key=pwr_down?1:boot_down?2:0;
    if(b->blocked || (pwr_down && boot_down) || (key && b->held && key!=b->held)) {
        *b=(buttons175_t){.blocked=key!=0};
        return BTN175_NONE;
    }
    enum button175_event event=BTN175_NONE;
    if(!b->held && b->pending && ms-b->released_at>BTN175_DOUBLE_MS) {
        event=b->pending==1?BTN175_WAKE:BTN175_TALK;
        b->pending=0;
    }
    if(key) {
        if(!b->held) {
            if(b->pending && b->pending!=key) b->pending=0;
            b->down_at=ms;
            b->held=key;
        }
        return event;
    }
    if(!b->held) return event;
    uint8_t released=b->held;
    b->held=0;
    uint32_t duration=ms-b->down_at;
    if(duration<BTN175_DEBOUNCE_MS) return BTN175_NONE;
    if(released==1 && duration>=BTN175_OFF_MS) {
        b->pending=0;
        return BTN175_OFF;
    }
#if defined(CODOL_COMPANION) && CODOL_COMPANION
    /* Only the physical S3 build opts into these intermediate holds.
     * A pending double press retains priority for microphone privacy. */
    if(released==1 && !b->pending && duration>=1000) {
        return duration>=2000?BTN175_PHONE:BTN175_SKY;
    }
#endif
    if(released==2 && duration>=BTN175_GALLERY_MS) {
        b->pending=0;
        return duration>=BTN175_PANEL_MS?BTN175_PANEL:BTN175_GALLERY;
    }
    /* A second press begun within the window may finish just outside it. */
    if(b->pending==released && b->down_at-b->released_at<=BTN175_DOUBLE_MS) {
        b->pending=0;
        return released==1?BTN175_MUTE:BTN175_SUMMARY;
    }
    b->pending=released;
    b->released_at=ms;
    return BTN175_NONE;
}

/* Contacts on the board need filtering on *both* edges. The Mac already
 * receives mouse down/up events. Both pass the stable levels to feed(). */
typedef struct {
    buttons175_t decoder;
    uint32_t changed;
    uint8_t raw,stable;
} contacts175_t;

static inline enum button175_event contacts175_sample(contacts175_t *c,uint32_t ms,
                                                      bool pwr,bool boot) {
    uint8_t raw=(pwr?1:0)|(boot?2:0);
    if(raw!=c->raw) { c->changed=ms; c->raw=raw; }
    uint32_t effective=ms;
    if(c->raw!=c->stable && ms-c->changed>=30) {
        c->stable=c->raw;
        effective=c->changed; /* timestamp both stable edges at the raw transition */
    }
    if(c->raw && !c->stable && c->decoder.pending &&
       c->changed-c->decoder.released_at<=BTN175_DOUBLE_MS)
        return BTN175_NONE; /* second down still settling */
    return buttons175_feed(&c->decoder,effective,(c->stable&1)!=0,(c->stable&2)!=0);
}

static inline void contacts175_init(contacts175_t *c,uint32_t ms,uint8_t levels,
                                    uint8_t woke) {
    *c=(contacts175_t){.raw=levels,.stable=levels,.changed=ms};
    /* A cold power-on or a cable reset with a key held is not a command.
     * A deep-sleep wake IS a press even if released during boot. */
    if((!woke && levels) || woke==3 || (levels && levels!=woke)) {
        c->decoder.blocked=true;
    } else if(woke && !levels) {
        c->decoder.pending=woke;
        c->decoder.released_at=ms;
    } else if(woke) {
        c->decoder.held=woke;
        c->decoder.down_at=ms-BTN175_DEBOUNCE_MS;
    }
}
