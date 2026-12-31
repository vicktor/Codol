#define _POSIX_C_SOURCE 200809L
#include "life02.h"
#include "listen02.h"
#include "echo02.h"
#include <assert.h>
#include <stdio.h>

static void test_link(void) {
    options02_t opt={.tag='S',.bright=40,.volume=30,.provider=1,.voice=10,.month=2,
                     .day=29,.quiet_from=22,.quiet_to=7,.second_q=-48};
    assert(wire02_settings(opt));
    assert(wire02_is_quiet(opt,23) && wire02_is_quiet(opt,6) && !wire02_is_quiet(opt,7));
    opt.day=30; assert(!wire02_settings(opt));
    opt.day=25; opt.voice=11; assert(!wire02_settings(opt));
    opt.voice=0; opt.second_q=-49; assert(!wire02_settings(opt));
    uint8_t wifi[108]={0},pkt[20]={'F'};
    memcpy(wifi,"codol",5); memcpy(wifi+33,"simulated",9);
    assert(wire02_wifi(wifi));
    fragments175_t f={0};
    delivery175_t d;
    for(int i=0;i<6;i++) {
        pkt[1]=i;
        memcpy(pkt+2,wifi+i*18,18);
        assert(companion175_receive(&f,&d,pkt,20,50*i)==(i==5));
    }
    assert(d.type=='F' && d.received==250 && !memcmp(d.text,wifi,108));
    wifi[103]=1; assert(!wire02_wifi(wifi));
    pkt[1]=0;
    assert(!companion175_receive(&f,&d,pkt,20,0));
    pkt[1]=1; assert(companion175_receive(&f,&d,pkt,20,5000)==-1);
    feedback02_t q={.event=3,.event_at=200};
    wire02_draft(&q,237,"borrador",200);
    for(int i=0;i<4;i++) {
        wire02_out(&q,pkt,201+i);
        assert(pkt[0]=='R' && wire02_read(pkt+1)==237 && pkt[5]==i);
        if(!i) assert(!memcmp(pkt+6,"borrador",8));
    }
    assert(!q.id && wire02_zero((uint8_t *)q.draft,sizeof q.draft));
    wire02_out(&q,pkt,205); assert(pkt[0]=='D' && pkt[2]==3);
    wire02_out(&q,pkt,206); assert(!pkt[2]);
    wire02_draft(&q,4,"late",200);
    wire02_out(&q,pkt,15200); assert(pkt[0]=='D' && !q.id);
    uint8_t cmd[20]={'G',1,21};
    assert(wire02_command(cmd)); cmd[2]=22; assert(!wire02_command(cmd));
    cmd[1]=9; assert(!wire02_command(cmd));
}
static void test_turns(void) {
    follow02_t f={true,UINT32_MAX-9};
    assert(follow02_wait(&f,14989,true,false,false));
    assert(!follow02_wait(&f,14990,true,false,false));
    f=(follow02_t){true,100};
    assert(follow02_wait(&f,15100,true,false,true));
    assert(!follow02_wait(&f,15101,false,false,true));
    f.active=true;
    assert(!follow02_wait(&f,200,true,true,false));
    listen02_t s={0};
    uint8_t review[20]={'A',12,1};
    for(unsigned i=1;i<=7;i++) {
        listen02_record(&s,false,.788f,500);
        assert(!listen02_correct(&s,review,600));
        review[8]=i;
        assert(listen02_correct(&s,review,601)==(i<=6));
        assert(!listen02_correct(&s,review,602));
    }
    assert(s.bias==-6 && listen02_threshold(&s,2)==.86f);
    listen02_record(&s,true,.99f,700);
    review[6]=1; review[2]=0;
    assert(!listen02_correct(&s,review,15700));
    life02_t life={0};
    options02_t opt={.month=1,.day=1};
    assert(life02_idle(&life,1,1704067200,0,&opt,NULL,false)==PELUSA_SALUDAR);
    assert(life02_idle(&life,2,1704067201,0,&opt,NULL,false)==PELUSA_GESTURES);
    assert(life02_idle(&life,46000,1704067246,0,&opt,NULL,false)==PELUSA_CUMPLEANOS);
}
static void test_echo(void) {
    echo02_t s={.noise=80};
    int16_t out[320]={0},mic[320]={0},delay[1280]={0};
    unsigned seed=42;
    for(unsigned k=0;k<110;k++) {
        for(unsigned i=0;i<160;i++) {
            unsigned idx=(k*160+i)%1280;
            seed=1664525u*seed+1013904223u;
            mic[2*i]=delay[idx]/2;
            if(k>=80) mic[2*i]+=i%40<20?6000:-6000;
            delay[idx]=out[2*i]=(int)(seed>>20)-2048;
        }
        bool cut=echo02_frame(&s,out,mic);
        if(k<80) assert(!cut);
    }
    assert(s.interrupted);
}
int main(void) {
    test_link(); test_turns(); test_echo();
    puts("OS 0.2 | BLE, corrections, turns, local scenes and synthetic echo OK");
}

