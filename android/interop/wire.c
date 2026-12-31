/* Còdol OS v2, bidirectional fixture. Stdin/stdout are binary only. */
#include "wire02.h"
#include <assert.h>
#include <stdio.h>

static fragments175_t f;
static delivery175_t d;
static uint32_t t=UINT32_MAX-400;
static uint8_t bytes[20];
static void receive(char type, int complete) {
    assert(fread(bytes,1,20,stdin)==20);
    assert(bytes[0]==(uint8_t)type);
    t+=30;
    assert(companion175_receive(&f,&d,bytes,20,t)==complete);
    if(complete) assert(d.type==type);
}
static void emit(const uint8_t *msg) {
    assert(fwrite(msg,1,20,stdout)==20);
}
int main(void) {
    for(int i=0;i<128;i++) {
        receive('S',1);
        options02_t settings;
        memcpy(&settings,d.text,sizeof settings);
        assert(wire02_settings(settings));
        assert(settings.bright==5+i%96 && settings.second_q==i%105-48);
        assert(settings.personal==i%4 && settings.quiet_to==(i+8)%24);
        emit((const uint8_t *)&settings);
        receive('P',1);
        receive('T',1);
        assert(wire02_read(bytes+1)==1800000000U+(unsigned)i && (int8_t)bytes[5]==-20);
        receive('B',1);
        assert(bytes[1]==i%6);
        const uint8_t keys[]={1,2,3,4,5,6,7,8,11,10};
        for(size_t j=0;j<sizeof keys;j++) { receive('A',1); assert(bytes[1]==keys[j]); }
        receive('G',1); assert(bytes[1]==8);
        receive('R',1); assert(wire02_read(bytes+1)==(uint32_t)(i+1));
        receive('A',1);
        assert(bytes[1]==12 && bytes[2]==i%2 && bytes[6]==i && bytes[7]==1 && bytes[8]==i && bytes[9]==4);
        for(int kind=1;kind<=4;kind++) for(int row=0;row<3;row++) {
            receive('L',1);
            assert(bytes[1]==kind+4*row);
            if(!row) assert(!memcmp(bytes+2,"MANANA",6));
        }
        for(int part=0;part<6;part++) receive('F',part==5);
        assert(!strcmp(d.text,"Red de prueba") && !strncmp(d.text+33,"solo-prueba-",12));

        feedback02_t q={.event=i%5,.event_at=t};
        q.metrics[3]=i%101;
        q.metrics[5]=56;
        wire02_u16(q.metrics+9,1000+i);
        wire02_u16(q.metrics+11,500+i);
        wire02_u16(q.metrics+16,300+i);
        wire02_u16(q.metrics+18,i);
        wire02_out(&q,bytes,t);
        emit(bytes);
        char value[57];
        snprintf(value,sizeof value,"Respuesta ficticia %d",i);
        wire02_draft(&q,i+1,value,t);
        for(int j=0;j<4;j++) { wire02_out(&q,bytes,t+j); emit(bytes); }
    }
    assert(getchar()==EOF);
    return 0;
}
