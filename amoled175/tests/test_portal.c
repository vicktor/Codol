#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "prefs175.h"
#include "gate175.h"
#include "portal_screen.h"
static uint16_t frame[480*480];
int main(void) {
    const char *ip="192.168.10.11";
    assert(gate175_origin("codol.local","http://codol.local",ip));
    assert(gate175_origin(ip,"http://192.168.10.11",ip));
    assert(gate175_origin("codol.local:80",NULL,ip));
    assert(!gate175_origin("codol.local.attacker.example",NULL,ip));
    assert(!gate175_origin("codol.local","http://invalid.local",ip));
    assert(!gate175_origin(ip,"null",ip));
    assert(!gate175_origin("localhost","http://localhost",ip));
    assert(!gate175_origin("codol.local:8000","http://codol.local",ip));
    gate175_t g={.pin="013475",.token="abcdefgh12345678abcdefgh12345678"};
    assert(!gate175_authorized(&g,g.token));
    for(int i=0;i<5;i++) assert(!gate175_pair(&g,"013470"));
    assert(g.failures==5 && !gate175_pair(&g,g.pin));
    g.failures=0;
    assert(!gate175_pair(&g,"13475") && gate175_pair(&g,"013475"));
    assert(!gate175_pair(&g,"013475") && !gate175_authorized(&g,g.pin));
    assert(gate175_authorized(&g,g.token) && !gate175_authorized(&g,""));
    assert(prefs175_valid(prefs175_factory()));
    assert(prefs175_valid((prefs175_t){5,0,0,0}));
    assert(!prefs175_valid((prefs175_t){4,101,1,1}));
    assert(!prefs175_valid((prefs175_t){55,42,1,2}));
    for(int st=WEB_CONNECTING;st<=WEB_INVALID;st++){
        memset(frame,0,sizeof frame);
        portal_screen(frame,st,g.pin,"255.255.255.255","20261229120500",70);
        assert(frame[20*480+240]!=frame[0]);
    }
    puts("Panel · PIN, bloqueo, origen, token, preferencias y estados en pantalla OK");
}
