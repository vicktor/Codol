#include "os175.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static os175_t o;
static uint16_t pixels[480*480+2];
static void reset(void) {
    os175_load(&o,(os175_saved_t){0},(os175_timers_t){0});
}
static enum os_action175 tap(int x,int y) { return os175_input(&o,OS_TAP,x,y,1000); }
static enum os_action175 move(enum os_gesture175 g) { return os175_input(&o,g,220,210,1000); }
static void capture(uint32_t t) {
    pixels[0]=0xaabb;
    pixels[480*480+1]=0x1234;
    os175_draw(pixels+1,&o,t);
    assert(pixels[0]==0xaabb && pixels[480*480+1]==0x1234);
}
static void gesturing(uint32_t t) {
    os175_touch_t s={0};
    assert(os175_touch(&s,true,200,215,t)==OS_NO_GESTURE);
    assert(os175_touch(&s,false,0,0,t+140)==OS_NO_GESTURE);
    assert(os175_touch(&s,false,0,0,t+399)==OS_NO_GESTURE);
    assert(os175_touch(&s,false,0,0,t+400)==OS_TAP);
    assert(s.x==200 && s.y==215);
    t+=500;
    assert(os175_touch(&s,true,204,205,t)==OS_NO_GESTURE);
    assert(os175_touch(&s,false,0,0,t+80)==OS_NO_GESTURE);
    assert(os175_touch(&s,true,209,196,t+135)==OS_NO_GESTURE);
    assert(os175_touch(&s,false,0,0,t+230)==OS_DOUBLE);
    assert(os175_touch(&s,false,0,0,t+540)==OS_NO_GESTURE);
    t+=600;
    for(int k=0;k<4;k++) {
        const enum os_gesture175 expect[]={OS_LEFT,OS_RIGHT,OS_UP,OS_DOWN};
        int d=k%2?-1:1;
        os175_touch(&s,true,220,250,t);
        os175_touch(&s,true,220-(k<2?100*d:0),250-(k>=2?100*d:0),t+100);
        assert(os175_touch(&s,false,0,0,t+300)==expect[k]);
        t+=330;
    }
    os175_touch(&s,true,160,150,t);
    os175_touch(&s,true,290,150,t+120);
    os175_touch(&s,true,150,150,t+260);
    assert(os175_touch(&s,false,0,0,t+361)==OS_PET);
    t+=400;
    os175_touch(&s,true,200,120,t);
    assert(os175_touch(&s,false,0,0,t+1800)==OS_HOLD);
    t+=2000;
    os175_touch(&s,true,200,120,t);
    assert(os175_touch(&s,false,0,0,t+6500)==OS_CLEAR);
    t+=7000;
    os175_touch(&s,true,240,240,t);
    os175_touch_reset(&s,t+100);
    os175_touch(&s,true,240,240,t+7000);
    assert(os175_touch(&s,false,240,240,t+7010)==OS_NO_GESTURE && s.blocked);
    assert(os175_touch(&s,false,240,240,t+7120)==OS_NO_GESTURE && !s.blocked);
    s.immediate=true;
    os175_touch(&s,true,10,220,t+7150);
    assert(os175_touch(&s,false,0,0,t+7200)==OS_TAP);
    os175_touch(&s,true,-1,151,t+7300);
    assert(s.blocked);
}
static void navigation(void) {
    reset();
    assert(!os175_visible(&o) && tap(240,240)==OS_TALK && move(OS_PET)==OS_PETTED);
    assert(move(OS_LEFT)==OS_WEATHER);
    move(OS_RIGHT);
    assert(o.page==OS_INBOX && !tap(230,366));
    move(OS_DOWN);
    assert(o.page==OS_HOME);
    move(OS_DOWN);
    assert(o.page==OS_CONTROL);
    assert(tap(378,133)==OS_PREFS && o.brightness==100);
    assert(tap(100,133)==OS_PREFS && o.brightness==5);
    assert(tap(102,216)==OS_PREFS && o.volume==0);
    assert(tap(149,287)==OS_MUTE && tap(331,287)==OS_LINK && tap(160,358)==OS_WIFI);
    tap(320,358);
    assert(o.page==OS_DESK);
    assert(tap(326,143)==OS_SAVE && o.saved.desk==1 && !os175_visible(&o));
    o.usb=true;
    assert(os175_visible(&o));
    move(OS_DOUBLE);
    assert(!os175_visible(&o));
    os175_tick(&o,15999,1);
    assert(!os175_visible(&o));
    os175_tick(&o,16000,1);
    assert(os175_visible(&o));
    for(unsigned m=0;m<3;m++) for(int i=0;i<6;i++) {
        os175_home(&o);
        move(OS_UP);
        for(unsigned j=0;j<m;j++) move(OS_LEFT);
        assert(o.page==OS_MENU && o.menu==m);
        enum os_action175 action=tap(154+i%2*172,143+i/2*96);
        if(m==2 && i>=4) assert(action==(i==4?OS_TRAIN:OS_SUMMARY));
        else {
            assert(o.page>OS_MENU && o.page<OS_PAGES);
            capture(1000);
            move(OS_DOWN);
            assert(o.page==OS_HOME);
        }
    }
    o.usb=false;
    move(OS_UP);
    os175_tick(&o,8999,0);
    assert(os175_visible(&o));
    os175_tick(&o,9000,0);
    assert(!os175_visible(&o));
    os175_load(&o,(os175_saved_t){.desk=255,.face=255},(os175_timers_t){0});
    assert(o.saved.desk==0 && o.saved.face==0);
}
static void timers(void) {
    reset();
    assert(!os175_tick(&o,0,100));
    assert(os175_action(&o,1,0,2)==OS_NONE && !o.timers.deadline[0]);
    os175_action(&o,1,86401,2);
    assert(!o.timers.deadline[0]);
    os175_action(&o,1,30,3);
    assert(o.timers.deadline[0]==130 && o.page==OS_TIMER);
    move(OS_LEFT);
    assert(o.slot==1);
    tap(350,270);
    tap(240,350);
    assert(o.timers.deadline[1]==100+11*60);
    os175_tick(&o,1004,110);
    tap(240,270);
    assert(!o.timers.deadline[1] && o.timers.paused[1]==650);
    os175_tick(&o,1005,111);
    tap(240,270);
    assert(o.timers.deadline[1]==761);
    const uint32_t sync=1735689600; /* 2025-01-01 00:00 UTC */
    os175_set_time(&o,111,sync);
    assert(o.timers.deadline[0]==sync+19 && o.timers.deadline[1]==sync+650);
    os175_timers_t rtc=o.timers;
    os175_load(&o,(os175_saved_t){0},rtc);
    assert(!os175_due(&o.saved,&o.timers,sync+18));
    assert(os175_due(&o.saved,&o.timers,sync+19));
    assert(os175_tick(&o,6,sync+21)==OS_TONE && o.page==OS_RING && o.ring==1);
    assert(!os175_due(&o.saved,&o.timers,sync+22));
    os175_action(&o,4,1,10);
    assert(!o.timers.deadline[1]);
    os175_action(&o,2,0,10);
    assert(o.page==OS_POMODORO && o.timers.deadline[2]==sync+21+1500);
    assert(os175_tick(&o,11,sync+1521)==OS_TONE && o.timers.resting && o.ring==4);
    tap(240,333);
    assert(o.timers.deadline[2]==sync+1821 && o.page==OS_POMODORO);
    os175_action(&o,4,2,21);
    assert(!o.timers.deadline[2] && !o.timers.resting);
    o.saved.local_q=4;
    assert(os175_action(&o,3,1440,25)==OS_NONE && !o.saved.alarm_on);
    assert(os175_action(&o,3,120,26)==OS_SAVE);
    assert(!os175_due(&o.saved,&o.timers,sync+3599));
    assert(os175_tick(&o,30,sync+3602)==OS_TONE && o.ring==8);
    assert(!os175_tick(&o,31,sync+3604));
    tap(240,333);
    assert(o.timers.snooze==sync+3904 && o.page==OS_HOME);
    assert(!os175_due(&o.saved,&o.timers,sync+3903));
    assert(os175_tick(&o,32,sync+3904)==OS_TONE && o.ring==8);
    assert(os175_tick(&o,33,sync+86400+3604)==OS_TONE);
    assert(os175_action(&o,5,0,34)==OS_SAVE && !o.saved.alarm_on);
    assert(!os175_due(&o.saved,&o.timers,sync+2*86400+3600));
    o.page=OS_ALARM;
    o.saved.alarm_minute=0;
    assert(tap(175,267)==OS_SAVE && o.saved.alarm_minute==1380);
    assert(tap(305,267)==OS_SAVE && o.saved.alarm_minute==1439);
    assert(tap(305,134)==OS_SAVE && o.saved.alarm_minute==1380);
}
static void stopwatch(void) {
    reset();
    /* A stopwatch can start before Android supplies the time of day. */
    o.page=OS_TIMER;
    move(OS_RIGHT);
    assert(o.slot==2);
    tap(240,270);
    assert(o.timers.watch_running && !os175_due(&o.saved,&o.timers,86400));
    os175_tick(&o,9001,8);
    assert(o.page==OS_HOME && !os175_visible(&o));
    os175_timers_t rtc=o.timers;
    os175_load(&o,(os175_saved_t){0},rtc);
    const uint32_t utc=1735689600;
    os175_set_time(&o,15,utc);
    assert(o.timers.watch_elapsed==15 && !os175_due(&o.saved,&o.timers,utc));
    os175_action(&o,1,200,999);
    os175_tick(&o,1000,utc+20);
    move(OS_RIGHT);
    capture(1000);
    tap(240,270);
    assert(!o.timers.watch_running && o.timers.watch_elapsed==35);
    os175_tick(&o,1001,utc+70);
    tap(240,270);
    assert(o.timers.watch_running);
    os175_set_time(&o,utc+80,utc-100);
    assert(o.timers.watch_elapsed==45);
    tap(240,351);
    assert(!o.timers.watch_running && !o.timers.watch_elapsed);
    assert(o.timers.deadline[0]==utc+20);
}
static void phone(void) {
    reset(); o.linked=true;
    for(int i=1;i<=12;i++) os175_line(&o,(uint8_t)i,"Còdol!",7);
    for(int i=0;i<4;i++) for(int j=0;j<3;j++) assert(!strcmp(o.text[i][j],"CODOL!"));
    os175_line(&o,1,"Nueva nota",10);
    assert(!o.text[0][1][0] && !o.text[0][2][0]);
    char body[257]; memset(body,'Z',sizeof body);
    os175_line(&o,OS_LINE_DICTATED,body,sizeof body);
    assert(strlen(o.note)==192);
    o.page=OS_TASKS;
    assert(tap(240,238)==OS_TASK && o.task_done==2 && o.slide==1);
    os175_line(&o,2,"                  ",18);
    assert(!o.text[1][0][0] && !o.task_done && !tap(240,160));
    o.page=OS_MUSIC;
    assert(tap(109,242)==OS_PREV && tap(240,242)==OS_PLAY && tap(371,242)==OS_NEXT);
    o.page=OS_LOCATE;
    assert(tap(240,300)==OS_FIND);
    o.page=OS_NOTES;
    o.online=true;
    assert(!tap(240,342));
    o.usb=true;
    o.linked=false;
    assert(!tap(240,342));
    o.linked=true;
    assert(tap(240,342)==OS_DICTATE);
    o.page=OS_INBOX;
    os175_notice(&o,body,900);
    assert(!tap(240,368));
    o.can_reply=true;
    o.usb=false;
    assert(!tap(240,368));
    o.usb=true;
    assert(tap(240,368)==OS_REPLY);
    os175_notice(&o,body,900);
    assert(!o.can_reply && !tap(240,368));
    o.can_reply=true;
    o.muted=true;
    assert(!tap(240,368));
    o.muted=false;
    os175_tick(&o,10900,0);
    assert(!o.notice[0] && !o.can_reply);
    os175_forget(&o);
    assert(!o.note[0] && !o.text[0][0][0] && !o.text[3][2][0] && !o.task_done);
    o.linked=false;o.page=OS_MUSIC;
    assert(!tap(240,242));
}
static void calc(int key) { tap(132+key%4*72,143+key/4*56); }
static void calculator(void) {
    reset();
    o.page=OS_CALC;
    calc(13); calc(18); calc(9); calc(7); calc(13); calc(19); /* 2.5 × 2 */
    assert(!o.calc_error && o.number==5000);
    calc(3); calc(17); calc(19);
    assert(o.calc_error);
    calc(0);
    for(int i=0;i<7;i++) calc(4);
    assert(o.calc_error);
    calc(0); calc(12); calc(11); calc(14); calc(19); /* 1 - 3 */
    assert(!o.calc_error && o.number==-2000);
    calc(16); calc(2);
    assert(o.number==20);
}
static void rendering(void) {
    reset();
    o.epoch=1798708560;
    o.usb=o.linked=o.online=o.sky_valid=o.can_reply=true;
    o.sky=(weather175_t){.day=true,.code=63,.wind=11,.rain10=30};
    o.battery=100; o.brightness=100; o.volume=100;
    o.diag=(os175_diag_t){.temp_valid=true,.gyro_valid=true,.touch=true,.imu=true,
        .tilt_x=-30000,.tilt_y=30000,.x=-32768,.y=32767,.temp10=-32000,.mic_a=99,.mic_b=87};
    for(int i=1;i<=12;i++) os175_line(&o,(uint8_t)i,"ESTADO DE EJEMPLO",17);
    char body[193]; memset(body,'A',sizeof body);
    os175_notice(&o,body,1000);
    os175_line(&o,OS_LINE_DICTATED,body,sizeof body);
    for(int i=OS_HOME;i<OS_PAGES;i++) {
        o.page=(enum os_page175)i;
        for(int j=0;j<7;j++) {
            o.saved.desk=j%6; o.saved.face=j%3;
            o.menu=j%3; o.slide=j;
            capture(2000+j*300u);
        }
    }
    o.page=OS_DIAG; o.since=0; o.slide=1;
    capture(2000);
    for(int j=1;j<=480*480;j++) assert(pixels[j]==0xf800);
    o.usb=false;
    capture(2000);
    assert(!pixels[1]);
}
static void redraw(void) {
    reset();
    os175_cache_t cache={0};
    move(OS_UP);
    assert(os175_redraw(&cache,&o,1000));
    for(unsigned t=1040;t<9000;t+=40) {
        os175_tick(&o,t,t/1000);
        assert(!os175_redraw(&cache,&o,t)); /* the launcher need only draw once */
    }
    cache.valid=false;
    assert(os175_redraw(&cache,&o,9000));
    o.page=OS_CALC;
    assert(os175_redraw(&cache,&o,9001));
    calc(13);
    assert(os175_redraw(&cache,&o,9002));
    o.page=OS_NOTES;
    o.linked=o.usb=o.online=true;
    os175_line(&o,1,"UNO",3);
    assert(os175_redraw(&cache,&o,9003));
    os175_line(&o,1,"DOS",3);
    assert(os175_redraw(&cache,&o,9004));
    o.page=OS_INBOX;
    os175_notice(&o,"UNO",9100);
    assert(os175_redraw(&cache,&o,9100));
    os175_notice(&o,"DOS",9100);
    assert(os175_redraw(&cache,&o,9100));
    o.can_reply=true;
    assert(os175_redraw(&cache,&o,9100));
    assert(!os175_redraw(&cache,&o,19099));
    assert(os175_redraw(&cache,&o,19100)); /* even if the state task is busy */
    os175_forget(&o);
    assert(os175_redraw(&cache,&o,19101));
    o.page=OS_CLOCK;
    assert(os175_redraw(&cache,&o,19102));
    assert(!os175_redraw(&cache,&o,19103));
    o.epoch++;
    assert(os175_redraw(&cache,&o,19104));
    o.saved.face=1;
    assert(os175_redraw(&cache,&o,19105));
    o.page=OS_CALENDAR;o.saved.local_q=4;o.epoch=1735689600u-3601;
    assert(os175_redraw(&cache,&o,19106));
    o.epoch++;
    assert(os175_redraw(&cache,&o,19107));
    o.page=OS_DIAG;
    assert(os175_redraw(&cache,&o,19108));
    assert(os175_redraw(&cache,&o,19109));
    o.page=OS_HOME;o.saved.desk=2;o.sky_valid=true;
    assert(os175_redraw(&cache,&o,19110));
    assert(os175_redraw(&cache,&o,19111));
}
static uint32_t seed=0x5ade223b;
static uint32_t rnd(void) {
    seed^=seed<<13;
    seed^=seed>>17;
    seed^=seed<<5;
    return seed;
}
static void random_events(void) {
    uint32_t now=UINT32_MAX-15000,epoch=1704067200;
    os175_touch_t s={0};
    reset();
    for(int i=0;i<200000;i++) {
        unsigned n=rnd();
        o.usb=((n&4)>0);
        o.linked=o.online=o.usb;
        now+=n&1023;
        epoch+=rnd()%4;
        enum os_gesture175 g=os175_touch(&s,(rnd()&1)==1,(rnd()%562)-30,(rnd()%562)-30,now);
        if(n%7==0) g=rnd()%(OS_CLEAR+1);
        os175_input(&o,g,s.x,s.y,now);
        if(n%1033==0) os175_home(&o);
        if(n%1007==0) o.page=rnd()%OS_PAGES;
        if(n%39==0) os175_action(&o,rnd()%10,rnd()%3300,now);
        if(n%2009==0) {
            uint32_t old=epoch;
            epoch=rnd();
            os175_set_time(&o,old,epoch);
        }
        if(n%41==0) {
            uint8_t bytes[193];
            for(int j=0;j<193;j++) bytes[j]=rnd();
            os175_line(&o,rnd()%17,(const char*)bytes,sizeof bytes);
            os175_notice(&o,(const char*)bytes,now);
        }
        os175_tick(&o,now,epoch);
        if(n%331==0) capture(now);
        assert(o.slot<3 && o.saved.alarm_minute<1440 && o.saved.desk<6 && o.saved.face<3);
    }
}

int main(void) {
    gesturing(0);
    gesturing(UINT32_MAX-55);
    navigation();
    timers();
    stopwatch();
    calculator();
    phone();
    rendering();
    redraw();
    random_events();
    printf("OS 0.2 OK · gestos, vistas, agenda, calculadora, relojes, alarmas, privacidad y avisos (%zu B)\n",sizeof o);
}
