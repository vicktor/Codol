#include <assert.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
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
    /* Low gain after opening the microphone in a quiet room. */
    vad_reset(&v);
    memset(block,0,sizeof block);
    for(int j=0;j<8;++j) assert(!vad_feed_wake(&v,block,pcm,32000));
    for(int i=0;i<FRAME;++i) block[i]=(i/20)%2?-70:70;
    for(int j=0;j<20;++j) assert(!vad_feed_wake(&v,block,pcm,32000));
    assert(v.active);
    memset(block,0,sizeof block);
    for(int j=1;j<WAKE_QUIET;++j) assert(!vad_feed_wake(&v,block,pcm,32000));
    assert(vad_feed_wake(&v,block,pcm,32000)==28*FRAME);

    /* A 200 ms decaying tap followed by a pause must not steal the
     * following wake phrase or become its much louder first syllable. */
    for(int j=0;j<10;++j) {
        int amplitude=9000-630*j;
        for(int i=0;i<FRAME;++i) block[i]=(i/20)%2?-amplitude:amplitude;
        assert(!vad_feed_wake(&v,block,pcm,32000));
    }
    memset(block,0,sizeof block);
    for(int j=0;j<16;++j) assert(!vad_feed_wake(&v,block,pcm,32000));
    assert(!v.active);
    /* A short first word, 660 ms pause, second word, normal closing delay. */
    for(int i=0;i<FRAME;++i) block[i]=(i/20)%2?-1000:1000;
    for(int j=0;j<12;++j) assert(!vad_feed_wake(&v,block,pcm,32000));
    memset(block,0,sizeof block);
    for(int j=0;j<33;++j) assert(!vad_feed_wake(&v,block,pcm,32000));
    assert(v.active);
    for(int i=0;i<FRAME;++i) block[i]=(i/20)%2?-750:750;
    for(int j=0;j<17;++j) assert(!vad_feed_wake(&v,block,pcm,32000));
    memset(block,0,sizeof block);
    for(int j=1;j<WAKE_QUIET;++j) assert(!vad_feed_wake(&v,block,pcm,32000));
    assert(vad_feed_wake(&v,block,pcm,32000)==(3+12+33+17+5)*FRAME);
    assert(pcm[3*FRAME]==1000 && pcm[(3+12+33)*FRAME]==750 && pcm[32000]==71);

    /* Stable hum plus high-frequency hiss. No capture, even across a
     * complete two-second buffer. A new voice should still be detected. */
    for(int hz=50;hz<=120;hz+=10) {
        vad_reset(&v);
        for(int j=0;j<120;++j) {
            for(int i=0;i<FRAME;++i)
                block[i]=(int16_t)(600*sin(6.28318530718*hz*(j*FRAME+i)/16000)+(i%2?70:-70));
            assert(!vad_feed_wake(&v,block,pcm,32000));
        }
        assert(!v.active);
        for(int i=0;i<FRAME;++i) block[i]=(i/20)%2?-1300:1300;
        for(int j=0;j<3;++j) assert(!vad_feed_wake(&v,block,pcm,32000));
        assert(v.active);
    }
    puts("VAD. Silencio, señal débil, clics, pausas, zumbido y límites de memoria correctos.");
}
