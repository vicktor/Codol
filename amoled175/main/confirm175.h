#pragma once
#include "buttons175.h"

enum confirm175 { CONFIRM_NONE, CONFIRM_ERASE, DEMO_EMAIL, DEMO_MEETING, CONFIRM_DEVICE, CONFIRM_PACK, CONFIRM_OPTIONS, CONFIRM_NETWORK, CONFIRM_ACCESS, CONFIRM_PANEL, CONFIRM_LEARN, CONFIRM_DAY };
enum decision175 { WAIT175, ACCEPT175, CANCEL175 };
typedef struct { enum confirm175 what; uint32_t since; bool armed; } confirmation175_t;

/* A press already in flight when the screen appeared cannot authorize a
 * different operation. Only a fresh single BOOT press can consume it. */
static inline enum decision175 confirmation175_poll(confirmation175_t *c,uint32_t now,
                                  bool idle,bool cancel,enum button175_event key) {
    if(c->what==CONFIRM_NONE) return WAIT175;
    enum decision175 result=WAIT175;
    if(cancel || now-c->since>=15000 || (key!=BTN175_NONE && key!=BTN175_TALK))
        result=CANCEL175;
    else if(!c->armed) {
        if(idle && now-c->since>=250 && key==BTN175_NONE) c->armed=true;
    } else if(key==BTN175_TALK) result=idle?ACCEPT175:CANCEL175;
    if(result!=WAIT175) *c=(confirmation175_t){0};
    return result;
}

/* The portal runs without the audio/input task. Start afresh on each new
 * image, even if a key was held when the previous image was cancelled. */
typedef struct {
    contacts175_t keys;
    uint32_t last_busy;
    bool armed,ignored;
} install_key175_t;

static inline bool install_key175_poll(install_key175_t *k,uint32_t now,bool boot) {
    if(!k->armed) {
        /* Don't let the second half of a double press that straddled
         * WEB_PENDING count as an independent approval. */
        if(boot) { k->last_busy=now; k->ignored=true; }
        if(now-k->last_busy>=(k->ignored?BTN175_DOUBLE_MS+1:250)) k->armed=true;
        return false;
    }
    enum button175_event event=contacts175_sample(&k->keys,now,false,boot);
    return event==BTN175_TALK && !boot && !buttons175_busy(&k->keys.decoder);
}
