#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "card175.h"

static uint16_t screen[480*480];

static void verify_voice_gestures(void) {
    static const char *codes[]={"hug","celebrate","birthday","doubt","mail","calendar","question"};
    static const enum pelusa_gesture expected[]={
        PELUSA_ABRAZO,PELUSA_FELICITAR,PELUSA_CUMPLEANOS,PELUSA_DUDA,
        PELUSA_CORREO,PELUSA_CALENDARIO,PELUSA_PREGUNTAR
    };
    for(unsigned i=0;i<sizeof codes/sizeof codes[0];i++) {
        assert(voice_gesture_parse(codes[i])==expected[i]);
        face_draw_gesture(screen,expected[i],360);
        assert(screen[240*480+240]!=0);
    }
    static const char *bad[]={NULL,"","HUG","hug "," mail","calendar,mail","hug\n","1","sleep","talk"};
    for(unsigned i=0;i<sizeof bad/sizeof bad[0];i++) assert(voice_gesture_parse(bad[i])==PELUSA_GESTURES);
    enum pelusa_gesture hint=PELUSA_ABRAZO;
    assert(voice_query_gesture(NULL,0,NULL,NULL,&hint)==ESP_ERR_NOT_SUPPORTED);
    assert(hint==PELUSA_GESTURES);
    assert(voice_query(NULL,0,NULL,NULL)==ESP_ERR_NOT_SUPPORTED);
}

static void verify_ota(void) {
    /* A key spanning the upload, a double tap, noise and the two long
     * gestures cannot switch the boot slot. Use the real 10 ms cadence. */
    for(unsigned scenario=0;scenario<8;scenario++) {
        uint32_t start=UINT32_MAX-100;
        install_key175_t k={.last_busy=start};
        unsigned accepted=0;
        for(unsigned t=0;t<5000;t+=10) {
            bool down=t>=500 && t<600;
            if(scenario==1) down=t<600;
            if(scenario==2) down|=t>=900 && t<1000;
            if(scenario==3) down=t>=500 && t<520;
            if(scenario==4) down=t>=500 && t<1800;
            if(scenario==5) down=t>=500 && t<3700;
            if(scenario==6 && t==700) k=(install_key175_t){.last_busy=start+t};
            if(scenario==7) down=t<200 || (t>=520 && t<620);
            if(install_key175_poll(&k,start+t,down)) {
                assert(!down && t>950);
                accepted++;
            }
        }
        assert(accepted==(scenario==0));
    }
}

static void verify_confirm(void) {
    confirmation175_t c={.what=CONFIRM_ERASE,.since=UINT32_MAX-40};
    assert(confirmation175_poll(&c,UINT32_MAX-20,true,false,BTN175_TALK)==WAIT175);
    assert(confirmation175_poll(&c,300,false,false,BTN175_NONE)==WAIT175);
    assert(!c.armed);
    assert(confirmation175_poll(&c,340,true,false,BTN175_NONE)==WAIT175 && c.armed);
    assert(confirmation175_poll(&c,990,true,false,BTN175_TALK)==ACCEPT175);
    assert(c.what==CONFIRM_NONE);
    assert(confirmation175_poll(&c,995,true,false,BTN175_TALK)==WAIT175);
    for(int key=BTN175_NONE;key<=BTN175_GALLERY;key++) {
        c=(confirmation175_t){.what=DEMO_MEETING,.armed=true};
        enum decision175 expect=key==BTN175_TALK?ACCEPT175:key==BTN175_NONE?WAIT175:CANCEL175;
        assert(confirmation175_poll(&c,1100,true,false,key)==expect);
    }
    c=(confirmation175_t){.what=DEMO_EMAIL,.armed=true};
    assert(confirmation175_poll(&c,15000,true,false,BTN175_TALK)==CANCEL175);
    c=(confirmation175_t){.what=CONFIRM_ERASE,.armed=true};
    assert(confirmation175_poll(&c,1300,true,true,BTN175_TALK)==CANCEL175);
    assert(!c.armed);
}

int main(void) {
    verify_voice_gestures();
    verify_confirm();
    verify_ota();
    for(int pct=-1;pct<=101;pct++) {
        memset(screen,0,sizeof screen);
        battery175_draw(screen,pct,pct%2!=0);
        unsigned painted=0;
        for(int j=0;j<480*480;j++) if(screen[j]) {
            assert(j/480>=56 && j/480<80 && j%480>=170 && j%480<=310);
            painted++;
        }
        assert((painted>0)==(pct>=0 && pct<=100));
    }
    for(unsigned i=CARD_LOADING;i<=CARD_AUTH;i++) {
        memset(screen,0,sizeof screen);
        card175_t c={.kind=i,.what=CONFIRM_ERASE,
                     .day={.valid=true,.events=2,.emails=5,.first="1430"}};
        card175_draw(screen,c,500);
        int painted=0;
        for(int p=0;p<480*480;p++) painted+=screen[p]!=0;
        assert(painted>1000);
        if(i==CARD_DAY) {
            assert(screen[104*480+238]==0x77b9);
            c.day.events=0;
            c.day.partial=true;
            card175_draw(screen,c,500);
            assert(screen[104*480+238]!=0x77b9);
        }
    }
    puts("OK · Siete gestos de respuesta, resumen visual y confirmaciones con caducidad y uso único");
}
