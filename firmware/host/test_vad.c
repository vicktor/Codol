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
    /* 400 ms between words must not finish the wake phrase. */
    vad_reset(&v);
    for(int i=0;i<FRAME;++i) block[i]=(i/20)%2?-1250:1250;
    for(int i=0;i<17;i++) assert(!vad_feed_wake(&v,block,pcm,32000));
    memset(block,0,sizeof block);
    for(int i=0;i<20;i++) assert(!vad_feed_wake(&v,block,pcm,32000));
    for(int i=0;i<FRAME;++i) block[i]=(i/20)%2?-1250:1250;
    for(int i=0;i<18;i++) assert(!vad_feed_wake(&v,block,pcm,32000));
    memset(block,0,sizeof block);
    for(int i=1;i<WAKE_QUIET;i++) assert(!vad_feed_wake(&v,block,pcm,32000));
    assert(vad_feed_wake(&v,block,pcm,32000)==60*FRAME);
    /* A tap followed by silence must never become a training example. */
    for(int i=0;i<FRAME;++i) block[i]=(i/20)%2?-1100:1100;
    for(int i=0;i<3;i++) assert(!vad_feed_wake(&v,block,pcm,32000));
    memset(block,0,sizeof block);
    for(int i=0;i<WAKE_QUIET;i++) assert(!vad_feed_wake(&v,block,pcm,32000));
    assert(!v.active);
    /* Step up to persistent broadband noise. */
    for(int i=0;i<FRAME;++i) block[i]=i%2?-630:630;
    for(int i=0;i<150;i++) assert(!vad_feed_wake(&v,block,pcm,32000));
    assert(!v.active && pcm[32000]==71);
    /* The pause after one phrase may be louder than the background at
     * onset. Close both phrases separately even as the noise increases. */
    vad_reset(&v);
    for(int k=0;k<2;k++) {
        for(int i=0;i<FRAME;i++) block[i]=(i/20)%2?-1600:1600;
        for(int j=0;j<20;j++) assert(!vad_feed_wake(&v,block,pcm,32000));
        int floor=220+100*k;
        for(int i=0;i<FRAME;i++) block[i]=i%2?-floor:floor;
        for(int j=1;j<WAKE_QUIET;j++) assert(!vad_feed_wake(&v,block,pcm,32000));
        assert(vad_feed_wake(&v,block,pcm,32000)==25*FRAME);
        assert(!v.active);
    }
    puts("VAD. Silencio, pregrabación, fin de frase y límite de memoria correctos.");
}
