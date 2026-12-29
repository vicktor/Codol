#include "viseme.h"
#include <math.h>

enum { ORDER=12, MAX_SAMPLES=1024 };

/* Filtrado antes de diezmar a 8 kHz, preénfasis y rampa de 4 ms en
 * cada extremo. El anillo duplicado evita guardar una ventana entera. */
static void correlations(const int16_t *x, size_t n, float dc, float *r)
{
    float ring[2*ORDER]={0}, prev=0;
    unsigned head=0;
    for(size_t i=2;i+2<n;i+=2) {
        float v=(x[i-2]+4*x[i-1]+6*x[i]+4*x[i+1]+x[i+2])*(1.f/16.f)-dc;
        float z=v-.88f*prev;
        prev=v;
        size_t edge=i<n-i?i:n-i;
        if(edge<64) z*=edge*(1.f/64.f);
        r[0]+=z*z;
        for(unsigned j=0;j<ORDER;j++) r[j+1]+=z*ring[head+j];
        head=head?head-1:ORDER-1;
        ring[head]=ring[head+ORDER]=z;
    }
}

/* Levinson-Durbin, autocorrelación normalizada. La pequeña carga
 * diagonal estabiliza tonos casi puros y evita amplificar el ruido. */
static int predict(float *r, float *a)
{
    if(r[0]<1.f) return 0;
    float scale=.9999f/r[0], error=1.f;
    for(int k=1;k<=ORDER;k++) r[k]*=scale;
    a[0]=1.f;
    for(int k=1;k<=ORDER;k++) {
        float sum=r[k];
        for(int j=1;j<k;j++) sum+=a[j]*r[k-j];
        float reflection=-sum/error;
        if(fabsf(reflection)>=1.f) return 0;
        for(int j=1;j<=k/2;j++) {
            float left=a[j],right=a[k-j];
            a[j]=left+reflection*right;
            a[k-j]=right+reflection*left;
        }
        a[k]=reflection;
        error*=1.f-reflection*reflection;
    }
    return 1;
}

/* Mínimos del denominador LPC. Giro de 50 Hz por paso a 8 kHz.
 * Se evalúa |A|² directamente, sin FFT, raíces complejas ni logaritmos. */
static unsigned formants(const float *a,float *freq,float *power)
{
    const float cs=.999229036f,sn=.039259816f;
    float c=1.f,s=0.f,last=0.f,before=0.f;
    unsigned peaks=0;
    for(int k=0;k<=64;k++) {
        float re=a[ORDER],im=0.f;
        for(int j=ORDER-1;j>=0;j--) {
            float v=re*c-im*s+a[j];
            im=im*c+re*s;
            re=v;
        }
        float d=re*re+im*im;
        if(k>=5 && last<before && last<=d) {
            float delta=.5f*(before-d)/((before-last)+(d-last));
            freq[peaks]=50.f*(k-1+delta);
            power[peaks]=last;
            if(++peaks==4) break;
        }
        before=last;
        last=d;
        float next=c*cs-s*sn;
        s=s*cs+c*sn;
        c=next;
    }
    return peaks;
}

unsigned codol_viseme(const int16_t *pcm,size_t n)
{
    if(!pcm || n<160) return 0;
    if(n>MAX_SAMPLES) { pcm+=n-MAX_SAMPLES; n=MAX_SAMPLES; }
    int32_t sum=0;
    for(size_t i=0;i<n;i++) sum+=pcm[i];
    float dc=(float)sum/n;
    float energy=0.f,lag1=0.f,lag2=0.f,prev=0.f,prev2=0.f;
    unsigned crossings=0;
    for(size_t i=0;i<n;i++) {
        float x=pcm[i]-dc;
        energy+=x*x;
        lag1+=x*prev;
        lag2+=x*prev2;
        crossings+=(x>=0.f)!=(prev>=0.f);
        prev2=prev;
        prev=x;
    }
    float mean_square=energy/n;
    if(mean_square<40.f*40.f) return 0;
    unsigned fallback=mean_square<700.f*700.f?1:2;
    float c1=lag1/energy,c2=lag2/energy;
    if(c1>.993f) return 0; /* Predomina solo el zumbido grave del cierre. */
    /* En banda completa, una fricación difusa combina cruces por cero
     * rápidos y poca periodicidad. Rechazar tonos, ruido plano y sibilantes. */
    if(c1<.6f && crossings*100>n*28) {
        if(fabsf(c1)<.12f && fabsf(c2)<.12f) return fallback;
        float residual=c2-c1*c1, variance=1.f-c1*c1;
        if(variance*variance-residual*residual>.35f*variance)
            return (c1>-.24f || c2>-.1f) && c2>-.35f && c2<.65f?8:1;
    }
    float r[ORDER+1]={0},a[ORDER+1],f[4],p[4];
    correlations(pcm,n,dc,r);
    if(!predict(r,a)) return fallback;
    unsigned peaks=formants(a,f,p);
    if(peaks<2 || f[0]>1160.f || p[0]>1.2f) return fallback;
    /* Si el primer formante se divide en dos armónicos, agruparlos.
     * Un mínimo mucho más débil que sus vecinos no es otro formante. */
    float first=f[0];
    unsigned j=1;
    if(peaks>2 && f[1]<680.f && f[2]>1250.f && f[1]-first<270.f) {
        first=.5f*(first+f[1]);
        j=2;
    }
    if(j+1<peaks && p[j]>5.f*p[j+1] && p[j]>5.f*p[0]) j++;
    float second=f[j];
    if(second<650.f || second>3050.f || p[j]>.6f || p[j]>500.f*p[0]) return fallback;

    /* Zonas amplias de F1 y F2. La apertura se apoya en F1 y la
     * separación de vocales anteriores y redondeadas en F2. */
    if(first>=610.f && second>=1120.f && second<1820.f) return 3;
    if(second>=1540.f && first<740.f) return first<405.f?5:4;
    if(second<1400.f && first<760.f) {
        if(first<345.f && second>1040.f && c1>.95f) return 0;
        return first<451.f?7:6;
    }
    return fallback;
}
