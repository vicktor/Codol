#pragma once
#include "wire02.h"
#include "kws.h"
#include <stdbool.h>
#include <stdint.h>
/* Small supervised local calibrator. A correction applies to one exact
 * USB event, never to the next phrase or a different acoustic profile. */
typedef struct {
    uint32_t hits,misses,at;
    uint8_t score;
    int8_t bias;
    bool last,review;
} listen02_t;
static inline void listen02_record(listen02_t *s,bool hit,float score,uint32_t now) {
    s->last=hit; s->at=now;
    s->score=score>0 && score<=1?(uint8_t)(score*100+.5f):0;
    s->review=s->score>0;
    if(hit) ++s->hits; else ++s->misses;
}
static inline bool listen02_correct(listen02_t *s,const uint8_t *cmd,uint32_t now) {
    if(!s->review || now-s->at>=15000 || cmd[2]>1 || cmd[2]==s->last ||
       s->hits>65535 || s->misses>65535 || wire02_read(cmd+6)!=(s->hits|(s->misses<<16)))
        return false;
    s->review=false;
    if(cmd[2] && s->score>=65 && s->bias> -6) --s->bias;
    else if(!cmd[2] && s->bias<3) ++s->bias;
    else return false;
    return true;
}
static inline float listen02_threshold(const listen02_t *s,unsigned mode) {
    int t=(mode==1?98:mode==2?90:95)+s->bias;
    return (t<86?86:t>99?99:t)/100.f;
}
/* Keep a recent ambient estimate in USB mode only. Loud onsets do not
 * increase the floor. An unplug or explicit privacy switch ends the turn. */
typedef struct { bool active; uint32_t since; } follow02_t;
static inline bool follow02_wait(follow02_t *s,uint32_t t,bool usb,bool cancel,bool talking) {
    if(!usb || cancel || (t-s->since>=(talking?23000u:15000u))) s->active=false;
    return s->active;
}
