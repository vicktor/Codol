#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "controls175.h"
#include "gallery175.h"

static uint16_t pixels[480*480];
static enum key175 press(uint32_t duration,bool touch,bool usb,bool ready) {
    controls175_t c={0};
    uint32_t down=UINT32_MAX-10;
    assert(controls175_feed(&c,down,touch,!touch,usb,ready)==HOLDING);
    return controls175_feed(&c,down+duration,false,false,usb,ready);
}

int main(void) {
    controls175_t c={.ignore=true};
    for(uint32_t i=0;i<2000;i+=20)
        assert(controls175_feed(&c,i,(i%100)<60,false,false,false)==NO_KEY);
    assert(controls175_feed(&c,2020,false,false,false,false)==NO_KEY && c.ignore);
    assert(controls175_feed(&c,2300,false,false,false,false)==NO_KEY && !c.ignore);
    assert(controls175_feed(&c,2400,true,false,false,false)==HOLDING);
    assert(controls175_feed(&c,2500,false,false,false,false)==TAP);
    assert(press(100,true,true,true)==TAP);
    assert(press(100,false,true,true)==NEXT_POSE);
    assert(press(100,false,true,false)==TAP);
    assert(press(2100,true,true,true)==ENROLL);
    assert(press(2999,false,true,true)==ENROLL);
    assert(press(3000,false,true,true)==WEB_PANEL);
    assert(press(6700,false,true,true)==WEB_PANEL);
    assert(press(6700,false,true,false)==NO_KEY);
    assert(press(6700,true,true,true)==CLEAR_PROFILE);
    assert(press(7000,true,false,false)==TAP);
    assert(press(5,false,true,true)==NO_KEY);
    for(unsigned i=1;i<=GALLERY175;i++) {
        memset(pixels,0,sizeof pixels);
        gallery175_draw(pixels,i,0);
        unsigned painted=0;
        for(int p=150;p<330;p++)
            for(int x=150;x<330;x++) painted+=pixels[p*480+x]!=0;
        assert(painted>1000);
        gallery175_draw(pixels,i,3150);
    }
    puts("OK · Toque único, liberación, pulsaciones y 30 vistas");
}
