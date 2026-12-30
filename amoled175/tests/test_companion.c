#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "companion175.h"

static uint16_t frame[480*480+2];
static void draw(phone175_t view) {
    frame[0]=0x1234; frame[480*480+1]=0xabcd;
    companion175_draw(frame+1,&view,3555);
    assert(frame[0]==0x1234 && frame[480*480+1]==0xabcd);
}
int main(void) {
    delivery175_t d;
    fragments175_t f={0};
    uint8_t sample[]={'W',63,1,112,110,89,13,0,11,0,16,45,'B','A','R','C','E','L','O','N'};
    assert(companion175_receive(&f,&d,sample,20,0)==1 && d.type=='W');
    assert(d.sky.temp==12 && d.sky.feels==10 && d.sky.humidity==89 && d.sky.code==63);
    assert(d.sky.wind==11 && d.sky.rain10==13 && strcmp(d.sky.city,"BARCELON")==0);
    uint32_t t=UINT32_MAX-90;
    phone175_t v={.page=PHONE_SKY,.sky=d.sky,.since=t};
    draw(v);
    assert(companion175_visible(&v,t+5499,false) && !companion175_visible(&v,t+5500,false));
    assert(companion175_visible(&v,t+17999,true) && !companion175_visible(&v,t+18000,true));
    for(unsigned i=0;i<20;i++) {
        uint8_t value=sample[i];
        sample[i]=255;
        assert(companion175_receive(&f,&d,sample,20,1)==((i==6 || i==8)?1:-1));
        sample[i]=value;
    }
    for(int n=0;n<20;n++) assert(companion175_receive(&f,&d,sample,n,t)<0);
    sample[0]='w'; sample[3]=0; sample[4]=200; sample[5]=100;
    sample[6]=136; sample[7]=19; sample[8]=244; sample[9]=1;
    assert(companion175_receive(&f,&d,sample,20,0)==1 && d.type=='w');
    assert(d.sky.temp==-100 && d.sky.feels==100 && d.sky.rain10==5000 && d.sky.wind==500);
    v.sky=d.sky;
    draw(v);
    for(unsigned i=0;i<7;i++) { companion175_demo(&v,i,t); draw(v); }
    for(int i=PHONE_PAIR;i<=PHONE_FAILED;i++) {
        v=(phone175_t){.page=i,.number=123456,.since=t};
        assert(!companion175_visible(&v,t+1,false));
        draw(v);
    }
    uint8_t msg[20]={'N',0};
    memset(msg+2,'A',18);
    assert(!companion175_receive(&f,&d,msg,20,t));
    msg[1]=1;
    assert(companion175_receive(&f,&d,msg,20,t+5000)<0);
    assert(companion175_receive(&f,&d,msg,20,t+1)<0);
    msg[1]=0;
    assert(!companion175_receive(&f,&d,msg,20,t));
    msg[1]=2;
    assert(companion175_receive(&f,&d,msg,20,t+1)<0);
    for(int i=0;i<6;i++) {
        msg[1]=i;
        memset(msg+2,'A'+i,18);
        assert(companion175_receive(&f,&d,msg,20,t+50*i)==(i==5));
    }
    assert(d.type=='N' && strlen(d.text)==108 && d.text[107]=='F');
    v=(phone175_t){.page=PHONE_NOTICE,.since=t};
    memcpy(v.notice,d.text,sizeof v.notice);
    draw(v);
    assert(!companion175_visible(&v,t,false) && !companion175_visible(&v,t+10000,true));
    msg[1]=0;
    assert(!companion175_receive(&f,&d,msg,20,t));
    assert(companion175_receive(&f,&d,(const uint8_t *)"X",1,t)==1 && !f.part && !d.text[0]);
    for(int c=0;c<=255;c++) {
        msg[2]=c;
        if(!c || c>=128 || c<32) assert(companion175_receive(&f,&d,msg,20,t)<0);
    }
    puts("OK · Tramas de Android, rangos, fragmentación, cancelación, caducidad y pantalla");
}
