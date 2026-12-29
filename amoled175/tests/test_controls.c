#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "controls175.h"
#include "gallery175.h"

static uint16_t pixels[480*480];
static enum key175 press(uint32_t duration,bool usb) {
    controls175_t c={0};
    uint32_t down=UINT32_MAX-10;
    assert(controls175_feed(&c,down,true,usb)==HOLDING);
    return controls175_feed(&c,down+duration,false,usb);
}

int main(void) {
    controls175_t c={.ignore=true};
    for(uint32_t i=0;i<2000;i+=20)
        assert(controls175_feed(&c,i,(i%100)<60,false)==NO_KEY);
    assert(controls175_feed(&c,2020,false,false)==NO_KEY && c.ignore);
    assert(controls175_feed(&c,2300,false,false)==NO_KEY && !c.ignore);
    assert(controls175_feed(&c,2400,true,false)==HOLDING);
    assert(controls175_feed(&c,2500,false,false)==TAP);
    assert(press(100,true)==TAP);
    assert(press(2100,true)==ENROLL);
    assert(press(6700,true)==CLEAR_PROFILE);
    assert(press(7000,false)==TAP);
    assert(press(5,true)==NO_KEY);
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
