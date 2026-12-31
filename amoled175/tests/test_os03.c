#include <assert.h>
#include <math.h>
#include <string.h>
#include <stdio.h>
#include "wire02.h"
#include "pitch03.h"
#include "coat03.h"
#include "confirm175.h"

static uint16_t screen[480*480+2];
static int16_t pcm[16000];
static unsigned tone(unsigned hz) {
    for(int i=0;i<16000;i++) pcm[i]=(int16_t)(11000*sin(6.28318530718*hz*i/16000));
    return pitch03_estimate(pcm,16000);
}
int main(void) {
    uint8_t cmd[20]={'K',1,180,255,190,202,210,212,1,1,1,1};
    delivery175_t d;
    fragments175_t f={0};
    assert(companion175_receive(&f,&d,cmd,20,0)==1 && !memcmp(d.text,cmd,20));
    cmd[9]=0; assert(!wire02_command(cmd)); cmd[10]=0; assert(wire02_command(cmd));
    cmd[11]=2; assert(!wire02_command(cmd)); cmd[11]=0; cmd[12]=1; assert(!wire02_command(cmd));
    uint8_t wash[20]={'H',1};
    assert(companion175_receive(&f,&d,wash,20,0)==1 && d.type=='H');
    wash[19]=1; assert(!wire02_command(wash));
    confirmation175_t c={.what=CONFIRM_DEVICE};
    assert(confirmation175_poll(&c,350,true,false,BTN175_TALK)==WAIT175);
    assert(confirmation175_poll(&c,500,true,false,BTN175_NONE)==WAIT175);
    assert(confirmation175_poll(&c,650,true,false,BTN175_TALK)==ACCEPT175);
    assert(confirmation175_poll(&c,700,true,false,BTN175_TALK)==WAIT175);
    c.what=CONFIRM_DEVICE;
    assert(confirmation175_poll(&c,15000,true,false,BTN175_TALK)==CANCEL175);
    c.what=CONFIRM_PACK;
    assert(confirmation175_poll(&c,100,true,true,BTN175_TALK)==CANCEL175);
    char label[109];
    memset(label,'W',108); label[108]=0;
    screen[0]=screen[480*480+1]=555;
    companion175_action(screen+1,label,"REVISAR ACCION",true);
    for(int y=0;y<480;y++) for(int x=0;x<480;x++) {
        if(screen[1+y*480+x]) assert((x-240)*(x-240)+(y-240)*(y-240)<230*230);
    }
    const int center=1+240*480+240;
    screen[center]=0xff32; screen[center+1]=0x1000;
    coat03_draw(screen+1,0,0x55ffcc,0x3388bb); assert(screen[center]==0xff32);
    coat03_draw(screen+1,1,0x55ffcc,0x3388bb); assert(screen[center]!=0xff32 && screen[center+1]==0x1000);
    assert(screen[0]==555 && screen[480*480+1]==555);
    static uint16_t expected[480*480],partial[480*480];
    for(int m=LISTENING;m<=SPEAKING;m+=2) {
        unsigned last=0;
        for(unsigned t=0;t<2700;t+=45) {
            unsigned level=t%97;
            face_draw(expected,m,t,level,0);
            coat03_draw(expected,1,0xb8fbe0,0x41bfc6);
            if(!t) memcpy(partial,expected,sizeof partial);
            else {
                enum face_damage d=face_update_voice(partial,m,t,level,t-45,last);
                coat03_frame(partial,1,0xb8fbe0,0x41bfc6,d);
                assert(!memcmp(expected,partial,sizeof partial));
            }
            last=level;
        }
    }
    assert(!pitch03_estimate(pcm,16000));
    pitch03_t trained={{tone(122),tone(113),tone(115)}};
    assert(pitch03_ready(&trained) && pitch03_near(&trained,tone(125)));
    assert(!pitch03_near(&trained,tone(225)));
    puts("OS 0.3: BLE, BOOT, approval layout, palettes and optional pitch filter OK");
}
