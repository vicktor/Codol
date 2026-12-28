#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "vad.h"
int main(void) {
    vad_t v;
    int16_t block[FRAME]={0},pcm[32001]={0};
    vad_reset(&v);
    for(int i=0;i<80;i++) assert(!vad_feed(&v,block,pcm,32000));
    for(int i=0;i<FRAME;i++) block[i]=i%2?-630:630;
    for(int i=0;i<30;i++) assert(!vad_feed(&v,block,pcm,32000));
    memset(block,0,sizeof block);
    for(int i=0;i<17;i++) assert(!vad_feed(&v,block,pcm,32000));
    assert(vad_feed(&v,block,pcm,32000)==38*FRAME);
    assert(!v.active);
    for(int i=0;i<FRAME;i++) block[i]=i%2?32767:-32768;
    pcm[32000]=71;
    for(int i=0;i<99;i++) assert(!vad_feed(&v,block,pcm,32000));
    assert(vad_feed(&v,block,pcm,32000)==32000 && pcm[32000]==71);
    puts("VAD. Silencio, pregrabación, fin de frase y límite de memoria correctos.");
}
