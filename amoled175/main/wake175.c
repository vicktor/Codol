#include "wake175.h"
#include "kws.h"
#include <math.h>
#include "model175.inc"

/* Keep the uncalibrated classifier score separate from the template score. */
int wake175_detect(const int16_t *pcm, size_t count, float *confidence,float cutoff) {
    int8_t data[256];
    if (confidence) *confidence=0;
    if (!codol_kws_features(pcm,count,data)) return WAKE_OTHER;
    float logit[3];
    for (int j=0;j<3;j++) logit[j]=net_offset[j]*step_offset;
    for (int h=0;h<48;h++) {
        int32_t acc=0;
        for (int i=0;i<256;i++) acc+=data[i]*net_input[256*h+i];
        float a=tanhf(acc*(step_input/30.0f)+net_bias[h]*step_bias);
        for (int j=0;j<3;j++) logit[j]+=a*net_output[j*48+h]*step_output;
    }
    int winner=logit[0]>logit[1]?0:1;
    if (logit[winner]<=logit[2]) return WAKE_OTHER;
    float score=1.0f/(1+expf(logit[2]-logit[winner])+expf(logit[1-winner]-logit[winner]));
    if (confidence) *confidence=score;
    return score>=cutoff ? winner : WAKE_OTHER;
}
int wake175_predict(const int16_t *pcm,size_t n,float *score) {
    return wake175_detect(pcm,n,score,0.95f);
}
