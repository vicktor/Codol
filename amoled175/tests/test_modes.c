#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <zlib.h>
#include "modes175.h"
#include "settings175.h"
#include "wake175.h"
#include "kws.h"
static void seal(settings175_t *s) {
    uint32_t crc=crc32(0,(const uint8_t *)s,426);
    for(int i=0;i<4;i++) s->crc[i]=(uint8_t)(crc>>(8*i));
}
int main(void) {
    for(int i=0;i<8;i++) {
        bool usb=i&1, timer=i&2, touch=i&4;
        enum boot175 mode=boot175_mode(usb,timer,touch);
        assert((mode==ASK_NOW)==touch);
        assert((mode==DESK)==(usb && !touch));
        assert((mode==PROBE_SLEEP)==(!usb && timer && !touch));
        assert((mode==COLD_SLEEP)==(!usb && !timer && !touch));
    }
    for(int state=REST; state<MOODS; ++state) {
        assert(!mode175_wake_mic(state,false));
        assert(mode175_wake_mic(state,true)==(state==READY));
    }
    assert(mode175_tick(READY,true,false,false,UINT32_MAX)==KEEP);
    assert(mode175_tick(READY,false,true,false,0)==STANDBY);
    assert(mode175_tick(LISTENING,false,false,false,7999)==KEEP);
    assert(mode175_tick(LISTENING,false,false,false,8000)==END_TURN);
    assert(mode175_tick(LISTENING,false,true,false,8000)==KEEP);
    assert(mode175_tick(LISTENING,true,true,false,16000)==END_TURN);
    assert(mode175_tick(LEARNING,false,true,true,0)==END_TURN);
    assert(mode175_tick(FAILURE,true,false,true,1800)==RETRY_TAKE);
    assert(mode175_tick(FAILURE,false,false,true,1800)==END_TURN);
    assert(mode175_tick(SPEAKING,false,false,false,8000)==KEEP);
    settings175_t s={{0},"test", "abcdefgh","https://example.org/voice",
                     "a1234567890123456789012345678901",{0}};
    memcpy(s.magic,"CODOL175",8);
    seal(&s);
    assert(settings175_valid(&s));
    const char *prefixes[]={"sk-","AIza","AQ.","emp_","emps_"};
    for(size_t i=0;i<sizeof(prefixes)/sizeof(prefixes[0]);i++) {
        settings175_t private_key=s;
        memcpy(private_key.token,prefixes[i],strlen(prefixes[i]));
        seal(&private_key);
        assert(!settings175_valid(&private_key));
    }
    settings175_t local=s;
    local.url[0]=local.token[0]=0;
    seal(&local);
    assert(settings175_network(&local) && !settings175_valid(&local));
    local.ssid[0]=0;
    seal(&local);
    assert(!settings175_network(&local));
    s.ssid[1]='i';
    assert(!settings175_valid(&s));
    strcpy(s.url,"http://example.org/voice");
    seal(&s);
    assert(!settings175_valid(&s));
    strcpy(s.url,"https://example.org/voice");
    s.token[0]='\n';
    seal(&s);
    assert(!settings175_valid(&s));
    memset(&s,255,sizeof s);
    assert(!settings175_valid(&s));
    static int16_t silent[CODOL_KWS_MAX_SAMPLES];
    float score=42;
    assert(wake175_predict(silent,CODOL_KWS_MAX_SAMPLES,&score)==WAKE_OTHER && score==0);
    assert(wake175_predict(silent,0,NULL)==WAKE_OTHER);
    puts("OK · USB, batería, toque, privacidad, tiempos, credenciales y silencio");
}
