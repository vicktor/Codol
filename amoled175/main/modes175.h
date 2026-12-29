#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "face.h"

enum boot175 { PROBE_SLEEP, COLD_SLEEP, DESK, ASK_NOW, PREVIEW };
static inline enum boot175 boot175_mode(bool usb,bool timer,bool touch) {
    if(touch) return ASK_NOW;
    if(usb) return DESK;
    return timer?PROBE_SLEEP:COLD_SLEEP;
}

enum action175 { KEEP, STANDBY, END_TURN, RETRY_TAKE };
static inline enum action175 mode175_tick(enum codol_mood mood,bool usb,bool speech,
                                         bool retry,uint32_t age) {
    if(mood==READY && !usb) return STANDBY;
    if(mood==LEARNING && !usb) return END_TURN;
    if(mood==FAILURE && age>=1800) return retry && usb ? RETRY_TAKE : END_TURN;
    if((mood==LISTENING || mood==LEARNING) &&
       ((!speech && age>=8000) || age>=16000)) return END_TURN;
    return KEEP;
}
/* Do not treat ambient words as a question. Only the block after the tone
 * belongs to a query, even if connection state changed during the prompt. */
static inline bool mode175_wake_mic(enum codol_mood mood,bool usb) {
    return mood==READY && usb;
}
