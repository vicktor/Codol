#include "Acoustic.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>

/* Align to voiced content rather than to the microphone button. Keep
 * ambient context for the encoder, then pool over the spoken interval. */
int codol_acoustic_features(const float *weights,const int16_t *pcm,int count,float *features)
{
    if (!weights || !pcm || !features || count < 3200 || count > 32000) return 0;
    enum { PAD=3200, SAMPLES=38400, STEPS=SAMPLES/160, TOKENS=STEPS/2,
           WIDTH=CODOL_AUDIO_WIDTH, BINS=CODOL_AUDIO_BINS, LAYERS=CODOL_AUDIO_LAYERS };
    int frames=(count+159)/160;
    double mean=0, energy[200]={0}, peak=0, maxEnergy=0;
    for(int i=0;i<count;i++) mean+=pcm[i];
    mean/=count;
    for(int i=0;i<count;i++) {
        double x=pcm[i]-mean;
        energy[i/160]+=x*x;
        if(fabs(x)>peak) peak=fabs(x);
    }
    for(int i=0;i<frames;i++) if(energy[i]>maxEnergy) maxEnergy=energy[i];
    if(maxEnergy < 160.0*50*50 || peak<80) return 0;
    int first=0, last=frames;
    while(first<last && energy[first]<maxEnergy*.007) first++;
    while(first<last && energy[last-1]<maxEnergy*.007) last--;
    if(last-first < 10) return 0;
    int16_t *audio=calloc(SAMPLES,sizeof(int16_t));
    float *mel=malloc(STEPS*80*sizeof(float));
    float *encoded=malloc(TOKENS*WIDTH*LAYERS*sizeof(float));
    int ok=0;
    if(!audio || !mel || !encoded) goto done;
    for(int i=0;i<count;i++) audio[i+PAD]=(int16_t)((pcm[i]-mean)*(20200.0/peak));
    if(codol_acoustic_mel(audio,SAMPLES,mel)!=STEPS ||
       !codol_acoustic_encode(weights,mel,STEPS,encoded)) goto done;
    int begin=(PAD/160 + first)/2-1;
    int length=(PAD/160+last+1)/2+1-begin;
    for(int l=0;l<LAYERS;l++) {
        for(int p=0;p<BINS;p++) {
            int start=begin+length*p/BINS, end=begin+(length*(p+1)+BINS-1)/BINS;
            float *out=features+(l*BINS+p)*WIDTH;
            memset(out,0,WIDTH*sizeof(float));
            for(int t=start;t<end;t++) {
                const float *v=encoded+(l*TOKENS+t)*WIDTH;
                for(int j=0;j<WIDTH;j++) out[j]+=v[j];
            }
            for(int j=0;j<WIDTH;j++) {
                out[j]/=(end-start);
                if(!isfinite(out[j])) goto done;
            }
        }
    }
    ok=1;
done:
    free(audio);
    free(mel);
    free(encoded);
    return ok;
}

int codol_acoustic_expand(const void *src, size_t size, float *out)
{
    if (!src || !out || size != 2 * CODOL_ENCODER_WEIGHTS) return 0;
    for (size_t i = 0; i < CODOL_ENCODER_WEIGHTS; i++) {
        __fp16 value;
        memcpy(&value, (const char *)src + i * 2, 2);
        out[i] = value;
        if (!isfinite(out[i])) return 0;
    }
    return 1;
}
