#include "motion175.h"
#include <assert.h>
#include <limits.h>
#include <stdio.h>

static motion175_t m;
static uint32_t t,step;
static uint32_t sample(int x,int y,int z) {
    uint32_t ev=motion175_feed(&m,t,x,y,z);
    assert(m.tilt_x>=-1000 && m.tilt_x<=1000);
    assert(m.tilt_y>=-1000 && m.tilt_y<=1000);
    t+=step;
    return ev;
}
static uint32_t pose(unsigned ms,int x,int y,int z) {
    uint32_t out=0;
    for(unsigned a=0;a<ms;a+=step) {
        uint32_t e=sample(x,y,z);
        assert(!(e&out));
        out|=e;
    }
    return out;
}
static uint32_t demo(int which) {
    uint32_t out=0;
    for(unsigned a=0;a<2000;a+=step) {
        int x,y,z;
        motion175_demo(which,a,&x,&y,&z);
        uint32_t e=sample(x,y,z);
        assert(!(e&out));
        out|=e;
    }
    return out;
}
static void traces(void) {
    for(int i=0;i<DEMO_COUNT;i++) {
        motion175_reset(&m,false);
        const uint32_t expect[DEMO_COUNT]={MOTION_LIFT,0,0,MOTION_SHAKE,
            MOTION_MUTE,MOTION_TABLE,MOTION_DOUBLE,0};
        uint32_t events=demo(i);
        if(events!=expect[i]) fprintf(stderr,"demo %d, dt %u, got %u expected %u\n",i,step,events,expect[i]);
        assert(events==expect[i]);
        if(i==DEMO_LEFT) assert(m.tilt_x< -435);
        if(i==DEMO_RIGHT) assert(m.tilt_x>435);
        if(i==DEMO_DOWN) {
            assert(m.muted);
            assert(demo(DEMO_UP)==MOTION_UNMUTE);
            assert(!m.muted && m.on_table);
        }
    }
}
static void test_lift(void) {
    motion175_reset(&m,true);
    assert(pose(300,0,800,600)==0);
    assert(pose(100,0,800,600)==MOTION_LIFT);
    assert(pose(2000,0,800,600)==0);
    assert(pose(320,0,0,1000)==0);
    assert(pose(300,0,0,1000)==MOTION_TABLE);
    assert(m.on_table);
    assert(pose(900,0,0,1000)==0);
    assert(pose(500,0,800,600)==MOTION_LIFT);
    assert(!m.on_table);
    /* Starting with the screen already tilted cannot open the mic. */
    motion175_reset(&m,false);
    assert(pose(900,0,800,600)==0);
    assert(demo(DEMO_TABLE)==MOTION_TABLE);
    /* Movement briefly tilts the unit then it bounces back. */
    motion175_reset(&m,true);
    assert(pose(100,0,800,600)==0);
    assert(pose(850,0,0,1000)==0);
    /* Long gaps must not confirm an unknown transition. */
    assert(pose(90,0,800,600)==0);
    t+=800;
    assert(pose(500,0,800,600)==0);
    /* Shaking the case before raising it must not trigger activation. */
    motion175_reset(&m,true);
    assert(demo(DEMO_SHAKE)==MOTION_SHAKE);
    assert(pose(350,0,800,600)==MOTION_LIFT); /* rearmed after resting on table */
    motion175_reset(&m,true);
    for(unsigned i=0;i<800;i+=step) {
        int x,y,z;
        motion175_demo(DEMO_SHAKE,i,&x,&y,&z);
        assert(!(sample(x,y,z)&(MOTION_DOUBLE|MOTION_LIFT)));
    }
    assert(pose(1600,0,800,600)==0);
}
static void test_mute(void) {
    motion175_reset(&m,true);
    assert(pose(130,0,20,-982)==0);
    assert(!m.muted);
    assert(pose(300,0,20,-982)==MOTION_MUTE);
    assert(m.muted && !m.on_table);
    assert(pose(800,0,20,-982)==0);
    for(int i=0;i<120;i++) assert(!sample((i%2?1:-1)*1450,15,-980));
    assert(m.muted);
    t+=1000;
    assert(pose(500,950,0,180)==0);
    assert(m.muted);
    assert(pose(180,950,0,255)==0);
    assert(m.muted);
    assert(pose(200,20,800,600)==0);
    assert(pose(300,20,800,600)==MOTION_UNMUTE);
    assert(!m.muted);
}
static void test_impulses(void) {
    motion175_reset(&m,true);
    assert(pose(100,0,0,1000)==0);
    assert(pose(20,0,0,1940)==0);
    assert(pose(700,0,0,1000)==0);
    assert(pose(20,0,0,1940)==0);
    assert(pose(30,0,0,1000)==0);
    assert(pose(20,0,0,1940)==0);
    assert(pose(750,0,0,1000)==0);
    assert(pose(20,35,-20,1840)==0);
    assert(pose(180,0,0,1000)==0);
    assert(pose(20,50,45,230)==0);
    assert(pose(200,0,0,1000)==MOTION_DOUBLE);
    assert(pose(2600,0,0,1000)==0);
    /* Sustained pressure and ordinary handling are not double taps. */
    for(int i=0;i<2;i++) {
        assert(pose(100,0,0,1800)==0);
        assert(pose(200,0,0,1000)==0);
    }
}
static void test_noise(void) {
    motion175_reset(&m,true);
    for(unsigned i=0;i<4000;i+=step) {
        int sign=i%48<24?1:-1;
        assert(!sample(75*sign,25,-20*sign+1000));
    }
    /* Walk-like swinging with the screen tilted. No pickup while moving
     * or when it finally comes to rest after several seconds of walking. */
    for(unsigned i=0;i<4000;i+=step) {
        int sign=i%460<230?1:-1;
        assert(!sample(150*sign,800,600+150*sign));
    }
    assert(!pose(1000,0,800,600));
    assert(!pose(400,0,0,0));
    sample(INT_MIN,INT_MAX,INT_MAX);
    sample(INT_MAX,INT_MIN,INT_MIN);
}
static uint32_t seed=517276;
static int jitter(int max) {
    seed=1664525u*seed+1013904223;
    return (int)(seed>>8)%(max*2+1)-max;
}
static void jittered_traces(void) {
    const uint32_t expect[DEMO_COUNT]={MOTION_LIFT,0,0,MOTION_SHAKE,
        MOTION_MUTE,MOTION_TABLE,MOTION_DOUBLE,0};
    for(int i=0;i<DEMO_COUNT;i++) for(int trial=0;trial<1000;trial++) {
        motion175_reset(&m,false);
        uint32_t events=0;
        for(unsigned ms=0;ms<2200;ms+=step) {
            int x,y,z;
            motion175_demo(i,ms,&x,&y,&z);
            x+=jitter(20); y+=jitter(20); z+=jitter(20);
            step=(uint32_t)(9+jitter(2));
            uint32_t e=sample(x,y,z);
            assert(!(events&e));
            events|=e;
        }
        assert(events==expect[i]);
    }
}
int main(void) {
    for(step=8;step<=10;step++) {
        t=UINT32_MAX-720;
        traces();
        t=UINT32_MAX-175;
        test_lift();
        test_mute();
        test_impulses();
        test_noise();
    }
    jittered_traces();
    puts("OK · 8 gestos, 8000 trazas sintéticas con ruido, pasos, privacidad, impulsos y reloj");
}
