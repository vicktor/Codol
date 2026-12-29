#include "viseme.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>

enum { RATE=16000, N=1024 };
static int16_t pcm[N];
static const double tau=6.283185307179586;
static uint32_t seed=10232026;
static int noise(void) {
    seed=1664525u*seed+1013904223u;
    return (int)(seed>>16)-32768;
}

/* Síntesis armónica independiente del predictor de la placa. Los tres
 * formantes modulan la amplitud de los múltiplos de la fundamental. */
static void vowel(const int *formants,int pitch,int peak,unsigned n) {
    double y[N]={0},maximum=0;
    for(int k=1;k*pitch<7800;k++) {
        double f=k*pitch, gain=1.f/sqrt(k);
        const double widths[]={65,100,115},weights[]={1,.55,.16};
        double envelope=0;
        for(int j=0;j<3;j++) {
            double d=(f-formants[j])/widths[j];
            envelope+=weights[j]/(1+d*d);
        }
        for(unsigned i=0;i<n;i++)
            y[i]+=gain*envelope*cos(tau*f*i/RATE+1.54*k*k);
    }
    for(unsigned i=0;i<n;i++) if(fabs(y[i])>maximum) maximum=fabs(y[i]);
    for(unsigned i=0;i<n;i++) pcm[i]=(int16_t)lround(peak*y[i]/maximum+113);
}

static void test_vowels(void) {
    const int f[][3]={
        {755,1320,2600},{475,1930,2510},{290,2330,2830},
        {500,930,2480},{315,810,2220}
    };
    const int pitches[]={95,120,145,170,195,220,245};
    const int levels[]={500,3400,21000};
    const unsigned sizes[]={640,800,N};
    unsigned hits=0,tests=0;
    for(unsigned v=0;v<5;v++) {
        unsigned correct=0,attempts=0;
        for(unsigned i=0;i<sizeof pitches/sizeof pitches[0];i++) {
            for(unsigned k=0;k<sizeof levels/sizeof levels[0];k++) {
                for(unsigned j=0;j<sizeof sizes/sizeof sizes[0];j++) {
                    vowel(f[v],pitches[i],levels[k],sizes[j]);
                    unsigned mouth=codol_viseme(pcm,sizes[j]);
                    assert(mouth<=8);
                    correct+=mouth==v+3;
                    attempts++;
                }
            }
        }
        printf("%c %u/%u  ","AEIOU"[v],correct,attempts);
        assert(correct*100>=attempts*80);
        hits+=correct;
        tests+=attempts;
    }
    printf("Vocales sintéticas %u/%u\n",hits,tests);
    assert(hits*100>=tests*90);
}

int main(void) {
    assert(!codol_viseme(NULL,640));
    assert(!codol_viseme(pcm,0));
    assert(!codol_viseme(pcm,N));
    for(unsigned i=0;i<N;i++) pcm[i]=32767;
    assert(!codol_viseme(pcm,N));
    for(unsigned i=0;i<N;i++) pcm[i]=(int16_t)(noise()/1024);
    assert(!codol_viseme(pcm,N));
    for(unsigned i=0;i<N;i++) pcm[i]=(int16_t)(1800*cos(tau*145*i/RATE));
    assert(!codol_viseme(pcm,N));
    /* Un tono sin dos formantes o ruido plano solo modulan la apertura. */
    for(int level=1;level<=2;level++) {
        int gain=level==1?300:5000;
        for(unsigned i=0;i<N;i++) pcm[i]=(int16_t)(gain*cos(tau*880*i/RATE));
        assert(codol_viseme(pcm,N)==(unsigned)level);
        for(unsigned i=0;i<N;i++) pcm[i]=(int16_t)(gain*noise()/32768);
        assert(codol_viseme(pcm,N)==(unsigned)level);
    }
    /* Fricación sintética de espectro ancho con distinta inclinación. */
    for(int sign=-1;sign<=1;sign+=2) {
        int prev=0;
        for(unsigned i=0;i<N;i++) {
            int v=noise()/40;
            pcm[i]=(int16_t)(v+sign*prev/2);
            prev=v;
        }
        assert(codol_viseme(pcm,N)==8);
    }
    test_vowels();
    return 0;
}
