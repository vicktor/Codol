#pragma once
#include <stdint.h>
#include <stdbool.h>
#ifndef CODOL_LIFT
#define CODOL_LIFT 1
#endif

/* Stored as four unsigned bytes, not a C bitfield. */
typedef struct { uint8_t brightness,volume,lift,gestures; } prefs175_t;
static inline prefs175_t prefs175_factory(void) {
    return (prefs175_t){56,50,CODOL_LIFT,1};
}
static inline bool prefs175_valid(prefs175_t p) {
    return p.brightness>=5 && p.brightness<=100 && p.volume<=100 &&
           p.lift<=1 && p.gestures<=1;
}
#ifdef ESP_PLATFORM
#include "nvs.h"
static inline prefs175_t prefs175_load(nvs_handle_t nv) {
    prefs175_t p;
    size_t size=sizeof p;
    if(nvs_get_blob(nv,"panel_v1",&p,&size)!=ESP_OK || size!=sizeof p || !prefs175_valid(p))
        return prefs175_factory();
    if(!CODOL_LIFT) p.lift=0;
    return p;
}
static inline bool prefs175_save(nvs_handle_t nv,prefs175_t p) {
    return prefs175_valid(p) && (CODOL_LIFT || !p.lift) &&
           nvs_set_blob(nv,"panel_v1",&p,sizeof p)==ESP_OK && nvs_commit(nv)==ESP_OK;
}
#endif
