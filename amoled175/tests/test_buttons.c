/* Exercise the AppKit edge decoder and the board's contact filter separately. */
#include <assert.h>
#include <stdio.h>
#include "buttons175.h"

enum { UP=0, PWR=1, BOOT=2, BOTH=3 };
typedef enum button175_event event_t;

static event_t single(unsigned key) { return key==PWR ? BTN175_WAKE : BTN175_TALK; }
static event_t twice(unsigned key) { return key==PWR ? BTN175_MUTE : BTN175_SUMMARY; }
static event_t edge(buttons175_t *b,uint32_t t,unsigned key) {
    return buttons175_feed(b,t,(key&PWR)!=0,(key&BOOT)!=0);
}

static void direct(unsigned key,uint32_t t) {
    /* Independent oracle for every millisecond around all three thresholds. */
    for(uint32_t duration=0;duration<=4010;duration++) {
        buttons175_t b={0};
        uint32_t up=t+duration;
        event_t expected=BTN175_NONE;
        if(duration>=20) {
            expected=single(key);
#ifdef CODOL_COMPANION
            if(key==PWR && duration>=1000) expected=duration>=2000?BTN175_PHONE:BTN175_SKY;
#endif
            if(key==PWR && duration>=4000) expected=BTN175_OFF;
            if(key==BOOT && duration>=1200) expected=BTN175_GALLERY;
            if(key==BOOT && duration>=3000) expected=BTN175_PANEL;
        }
        assert(edge(&b,t,key)==BTN175_NONE && buttons175_busy(&b));
        assert(edge(&b,up,key)==BTN175_NONE);
        bool short_press=expected==single(key);
        assert(edge(&b,up,UP)==(short_press?BTN175_NONE:expected));
        assert(buttons175_busy(&b)==short_press);
        assert(edge(&b,up+350,UP)==BTN175_NONE);
        assert(edge(&b,up+351,UP)==(short_press?expected:BTN175_NONE));
        assert(edge(&b,up+8000,UP)==BTN175_NONE && !buttons175_busy(&b));
    }

    /* The window applies to the second *down*, even if release happens later. */
    for(uint32_t gap=1;gap<=355;gap++) {
        buttons175_t b={0};
        assert(edge(&b,t,key)==BTN175_NONE);
        assert(edge(&b,t+60,UP)==BTN175_NONE);
        uint32_t second=t+60+gap;
        assert(edge(&b,second,key)==(gap<=350?BTN175_NONE:single(key)));
        assert(edge(&b,second+490,key)==BTN175_NONE);
        assert(edge(&b,second+500,UP)==(gap<=350?twice(key):BTN175_NONE));
        assert(edge(&b,second+851,UP)==(gap<=350?BTN175_NONE:single(key)));
        assert(!buttons175_busy(&b));
    }

    /* A spurious short second edge neither duplicates nor erases a valid tap. */
    buttons175_t b={0};
    assert(edge(&b,t,key)==BTN175_NONE);
    assert(edge(&b,t+50,UP)==BTN175_NONE);
    assert(edge(&b,t+100,key)==BTN175_NONE);
    assert(edge(&b,t+119,UP)==BTN175_NONE);
    assert(edge(&b,t+401,UP)==single(key));
    assert(!buttons175_busy(&b));

    unsigned other=key==PWR?BOOT:PWR;
    /* A different button replaces a pending tap. A chord or a direct swap
     * while held must disarm both buttons until a clean release. */
    assert(edge(&b,t+500,key)==BTN175_NONE);
    assert(edge(&b,t+570,UP)==BTN175_NONE);
    assert(edge(&b,t+660,other)==BTN175_NONE);
    assert(edge(&b,t+720,UP)==BTN175_NONE);
    assert(edge(&b,t+1071,UP)==single(other));
    for(unsigned conflict=0;conflict<2;conflict++) {
        b=(buttons175_t){0};
        assert(edge(&b,t,key)==BTN175_NONE);
        assert(edge(&b,t+40,conflict?BOTH:other)==BTN175_NONE);
        assert(buttons175_busy(&b));
        assert(edge(&b,t+5000,other)==BTN175_NONE);
        assert(edge(&b,t+6000,UP)==BTN175_NONE);
        assert(!buttons175_busy(&b));
        assert(edge(&b,t+7000,UP)==BTN175_NONE);
    }
}

/* Apply a physical level every millisecond, including contact bounce. */
typedef struct {
    contacts175_t contacts;
    uint32_t now;
    unsigned count;
    event_t events[4];
} trace_t;

static trace_t start(uint32_t now,unsigned levels,unsigned woke) {
    trace_t s={.now=now};
    contacts175_init(&s.contacts,now,levels,woke);
    return s;
}

static void drive(trace_t *s,unsigned levels,unsigned duration) {
    for(unsigned i=0;i<duration;i++) {
        event_t e=contacts175_sample(&s->contacts,s->now++,(levels&PWR)!=0,(levels&BOOT)!=0);
        if(e!=BTN175_NONE) {
            assert(s->count<sizeof s->events/sizeof s->events[0]);
            s->events[s->count++]=e;
        }
    }
}

static void expect(trace_t *s,event_t event) {
    drive(s,UP,800);
    assert(!buttons175_busy(&s->contacts.decoder));
    assert(s->count==(event==BTN175_NONE?0u:1u));
    if(s->count) assert(s->events[0]==event);
}

static void bounce(unsigned key,uint32_t t) {
    trace_t s=start(t,UP,UP);
    drive(&s,key,29);
    expect(&s,BTN175_NONE);
    s=start(t,UP,UP);
    drive(&s,key,8); drive(&s,UP,10); drive(&s,key,70);
    drive(&s,UP,9); drive(&s,key,10); drive(&s,UP,90);
    drive(&s,key,10);
    expect(&s,single(key));

    s=start(t,UP,UP);
    drive(&s,key,90); drive(&s,UP,90); drive(&s,key,50);
    drive(&s,UP,9); drive(&s,key,5);
    expect(&s,twice(key));

    s=start(t,UP,UP);
    drive(&s,key,110); drive(&s,BOTH,70); drive(&s,key,4000);
    expect(&s,BTN175_NONE);
}

static void wake(unsigned key,uint32_t t) {
    /* A cold/reset-held key is never a command, even after a long hold. */
    trace_t s=start(t,key,UP);
    drive(&s,key,4500);
    expect(&s,BTN175_NONE);
    drive(&s,key,80);
    expect(&s,single(key));

    /* A wake pulse may already have ended when the CPU reaches app_main. */
    s=start(t,UP,key);
    expect(&s,single(key));
    s=start(t,key,key);
    drive(&s,key,1);
    expect(&s,single(key));
    s=start(t,key,key);
    drive(&s,key,90); drive(&s,UP,100); drive(&s,key,90);
    expect(&s,twice(key));
    s=start(t,UP,key);
    drive(&s,UP,340); drive(&s,key,130);
    expect(&s,twice(key));

    /* Conflicting wake masks and levels cannot authorize a command. */
    s=start(t,key,BOTH);
    drive(&s,key,4500);
    expect(&s,BTN175_NONE);
    s=start(t,key,key==PWR?BOOT:PWR);
    drive(&s,key,4500);
    expect(&s,BTN175_NONE);
    s=start(t,UP,BOTH);
    expect(&s,BTN175_NONE);
}

static void raw_boundaries(unsigned key,uint32_t t) {
    for(unsigned gap=349;gap<=351;gap++) {
        trace_t s=start(t,UP,UP);
        drive(&s,key,80); drive(&s,UP,gap); drive(&s,key,200);
        if(gap<=350) expect(&s,twice(key));
        else {
            drive(&s,UP,800);
            assert(s.count==2 && s.events[0]==single(key) && s.events[1]==single(key));
        }
    }
    const unsigned durations[]={999,1000,1199,1200,1999,2000,2999,3000,3999,4000,8000};
    for(size_t i=0;i<sizeof durations/sizeof durations[0];i++) {
        unsigned ms=durations[i];
        event_t long_event=BTN175_NONE;
        if(key==BOOT && ms>=1200) long_event=ms>=3000?BTN175_PANEL:BTN175_GALLERY;
        if(key==PWR && ms>=4000) long_event=BTN175_OFF;
        for(unsigned second=0;second<2;second++) {
            trace_t s=start(t,UP,UP);
            if(second) { drive(&s,key,80); drive(&s,UP,200); }
            drive(&s,key,ms);
            assert(!s.count); /* no early talk or summary while held */
#ifdef CODOL_COMPANION
            if(!second && !long_event && key==PWR && ms>=1000) {
                expect(&s,ms>=2000?BTN175_PHONE:BTN175_SKY);
                continue;
            }
#endif
            expect(&s,long_event?long_event:(second?twice(key):single(key)));
        }
    }
}

int main(void) {
    const uint32_t origins[]={0,UINT32_MAX-10,UINT32_MAX-173,UINT32_MAX-1500};
    for(size_t i=0;i<sizeof origins/sizeof origins[0];i++) {
        for(unsigned key=PWR;key<=BOOT;key++) {
            direct(key,origins[i]);
            bounce(key,origins[i]);
            wake(key,origins[i]);
            raw_boundaries(key,origins[i]);
        }
    }
    puts("OK · PWR y BOOT, doble clic, duración, rebotes, cambios, arranque y desbordamiento");
}
