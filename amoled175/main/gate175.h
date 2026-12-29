#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
#include <strings.h>

/* One owner (HTTP worker). The board displays the random PIN, never HTTP.
 * In-memory tokens leave with the maintenance boot. */
typedef struct {
    char pin[7],token[33];
    unsigned failures;
    bool paired;
} gate175_t;
static inline bool gate175_match(const char *a,const char *b,size_t length) {
    if(!a || !b || strlen(a)!=length || strlen(b)!=length) return false;
    volatile uint8_t diff=0;
    for(size_t i=0;i<length;i++) diff|=(uint8_t)(a[i]^b[i]);
    return !diff;
}
static inline bool gate175_pair(gate175_t *gate,const char *pin) {
    if(gate->failures>=5 || gate->paired) return false;
    if(!gate175_match(gate->pin,pin,6)) {
        gate->failures++;
        return false;
    }
    gate->paired=true;
    gate->failures=0;
    return true;
}
static inline bool gate175_authorized(const gate175_t *gate,const char *token) {
    return gate->paired && gate175_match(gate->token,token,32);
}
static inline bool gate175_origin(const char *host,const char *origin,const char *ip) {
    if(!host || !*host || !ip || !*ip || strlen(host)>40) return false;
    char hostname[48];
    memcpy(hostname,host,strlen(host)+1);
    char *port=strchr(hostname,':');
    if(port) {
        if(strcmp(port,":80")) return false;
        *port=0;
    }
    if(strcasecmp(hostname,"codol.local") && strcmp(hostname,ip)) return false;
    /* Custom POST header plus no CORS prevents simple cross-site requests.
     * Browsers can omit Origin for same-origin GETs. */
    return !origin || (!strncasecmp(origin,"http://",7) && !strcasecmp(origin+7,hostname));
}
