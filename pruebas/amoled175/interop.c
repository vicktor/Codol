#include "companion175.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void) {
    fragments175_t f={0}; delivery175_t d; uint8_t bytes[20];
    uint32_t t=UINT32_MAX-400;
    for(int i=0;i<1000;i++) {
        assert(fread(bytes,1,20,stdin)==20);
        assert(companion175_receive(&f,&d,bytes,20,t++)==1);
        assert(d.type==(i%3?'w':'W') && d.sky.temp==i%201-100 && d.sky.feels==100-i%201);
        assert(d.sky.day==!(i%2) && d.sky.humidity==i%101 && d.sky.rain10==i*7%5001 && d.sky.wind==i%501);
        assert(d.sky.hour==i%24 && d.sky.minute==i%60);
        for(int k=0;k<2;k++) {
            for(int j=0;j<6;j++) {
                assert(fread(bytes,1,20,stdin)==20);
                t+=22;
                assert(companion175_receive(&f,&d,bytes,20,t)==(j==5));
            }
            assert(d.type=='N');
            if(!k) {
                assert(strstr(d.text,"NUEVO AVISO"));
                assert((strstr(d.text,"APLICACION")!=NULL)==(i%2));
            } else assert(strstr(d.text,"CORREO") && strstr(d.text,"JOSE") && strstr(d.text,"PRUEBA"));
        }
        assert(fread(bytes,1,1,stdin)==1);
        assert(companion175_receive(&f,&d,bytes,1,t)==1 && d.type=='X' && !d.text[0]);
    }
    assert(getchar()==EOF);
    puts("OK · 1000 partes + 2000 avisos + 1000 cancelaciones · Kotlin → C · ASan/UBSan");
}
