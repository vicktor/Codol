/* Supervised Mac session. Synthetic frequency sweeps, no microphone or files. */
#include "../main/kws.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "Fallo en la línea %d, %s\n", __LINE__, #test); \
    exit(EXIT_FAILURE); } } while (0)

enum { N = CODOL_KWS_RATE_HZ };
static int16_t pcm[N];
static uint8_t before[CODOL_KWS_MAX_BLOB], after[CODOL_KWS_MAX_BLOB];

static void sweep(int hz, int slope, bool descending)
{
    for (int i = 0; i < N; ++i) {
        double t = (double)i / N;
        if (descending) t = 1.0 - t;
        pcm[i] = (int16_t)(7000*sin(6.28318530718*(hz*t + slope*t*t)));
    }
}

static bool probe(int hz, int slope)
{
    sweep(hz, slope, true);
    bool hit = codol_kws_match(pcm,N,NULL);
    CHECK(codol_kws_can_review());
    CHECK(codol_kws_comparison_threshold() == codol_kws_last_cutoff());
    return hit;
}

static void corroboration(void)
{
    float initial = codol_kws_threshold();
    CHECK(!probe(200,950) && !codol_kws_review_used());
    CHECK(!probe(100,650) && codol_kws_correct(true));
    CHECK(!codol_kws_can_review() && !codol_kws_correct(true));
    CHECK(probe(100,650) && codol_kws_review_used());
    CHECK(codol_kws_correct(true) && codol_kws_corrections(true) == 1);
    /* A second playback of the same sweep cannot corroborate itself. */
    CHECK(!probe(200,950) && !codol_kws_review_used());
    CHECK(!probe(500,550) && codol_kws_correct(true));
    CHECK(codol_kws_corrections(true) == 2);
    /* Held out sweep differs from both corrected variants. */
    CHECK(probe(200,950) && codol_kws_review_used());
    CHECK(codol_kws_last_score() < 0.74f);
    CHECK(codol_kws_last_cutoff() < initial && codol_kws_threshold() == initial);
    CHECK(codol_kws_runner_up() >= codol_kws_last_cutoff() - 0.04f);
    codol_kws_sensitivity(CODOL_STRICT);
    CHECK(!probe(200,950) && !codol_kws_review_used());
    CHECK(codol_kws_last_cutoff() == CODOL_KWS_THRESHOLD);
    codol_kws_sensitivity(CODOL_AUTO);
    CHECK(!probe(1400,1750) && !codol_kws_review_used());
    CHECK(codol_kws_last_cutoff() == initial);
    /* A conflicting negative vetoes a match, and can itself be corrected. */
    CHECK(probe(200,950) && codol_kws_correct(false));
    CHECK(!probe(200,950) && codol_kws_excluded());
    CHECK(codol_kws_last_reason() == CODOL_KWS_EXCLUDED);
    CHECK(codol_kws_corrections(false) == 1 && codol_kws_correct(true));
    CHECK(codol_kws_corrections(false) == 0 && codol_kws_corrections(true) == 3);
    CHECK(probe(200,950) && !codol_kws_excluded());
    memset(pcm,0,sizeof pcm);
    CHECK(!codol_kws_match(pcm,N,NULL) && !codol_kws_can_review());
    CHECK(!codol_kws_correct(true) && !codol_kws_review_used());
    /* A false activation corrected on an original training sweep also
     * changes the decision. Removing that exclusion restores the match. */
    sweep(150,1150,false);
    CHECK(codol_kws_match(pcm,N,NULL) && !codol_kws_review_used());
    CHECK(codol_kws_correct(false));
    CHECK(!codol_kws_match(pcm,N,NULL) && codol_kws_review_used());
    CHECK(codol_kws_correct(true));
    CHECK(codol_kws_match(pcm,N,NULL) && !codol_kws_review_used());
}

static bool exclusion_probe(int i)
{
    if (i) return probe(900,250 + 100*i);
    /* Isolate the first negative from its neighbours to observe eviction. */
    sweep(150,1150,false);
    return codol_kws_match(pcm,N,NULL);
}

static void retention(void)
{
    for (int i = 0; i < 16; ++i) {
        probe(100,250 + 100*i);
        CHECK(codol_kws_correct(true));
        exclusion_probe(i);
        CHECK(codol_kws_correct(false));
        CHECK(codol_kws_corrections(true) == i+1 && codol_kws_corrections(false) == i+1);
    }
    for (int i = 0; i < 16; ++i) {
        CHECK(probe(100,250 + 100*i) && codol_kws_last_score() > 0.995f);
        CHECK(!exclusion_probe(i) && codol_kws_excluded());
    }
    /* Full banks recycle the oldest example only in their own class. */
    probe(1300,950);
    CHECK(codol_kws_correct(false) && codol_kws_corrections(false) == 16);
    CHECK(exclusion_probe(0) && !codol_kws_excluded());
    CHECK(probe(100,250) && codol_kws_last_score() > 0.995f);
    probe(1500,650);
    CHECK(codol_kws_correct(true) && codol_kws_corrections(true) == 16);
    probe(100,250);
    CHECK(codol_kws_last_score() < 0.995f);
}

static void profiles(void)
{
    /* Switching to the single word must neither train it on the greeting
     * nor let a pending correction modify the wrong bank. */
    CHECK(codol_kws_count()==3 && codol_kws_corrections(true)==16);
    codol_kws_sensitivity(CODOL_STRICT);
    probe(1300,950);
    CHECK(codol_kws_can_review());
    CHECK(!codol_kws_select_profile(2));
    CHECK(codol_kws_select_profile(1) && codol_kws_count()==0);
    CHECK(!codol_kws_can_review() && !codol_kws_correct(true));
    CHECK(!codol_kws_corrections(true) && !codol_kws_corrections(false));
    CHECK(codol_kws_consistency()<0);
    sweep(350,550,true);
    for (int i=0;i<3;i++) CHECK(codol_kws_train(pcm,N));
    CHECK(codol_kws_threshold()<CODOL_KWS_THRESHOLD);
    CHECK(codol_kws_consistency()>0.99f);
    CHECK(probe(350,550) && codol_kws_correct(false));
    CHECK(!probe(350,550) && codol_kws_excluded());
    for (int i=0;i<4;i++) {
        CHECK(codol_kws_select_profile(0) && !codol_kws_can_review());
        CHECK(codol_kws_threshold()==CODOL_KWS_THRESHOLD);
        CHECK(codol_kws_corrections(true)==16 && codol_kws_corrections(false)==16);
        CHECK(codol_kws_select_profile(1) && !codol_kws_can_review());
        CHECK(!probe(350,550) && codol_kws_excluded());
    }
    codol_kws_clear();
    CHECK(codol_kws_count()==0 && codol_kws_select_profile(0));
    CHECK(codol_kws_count()==3 && codol_kws_corrections(true)==16);
    CHECK(codol_kws_select_profile(1));
    codol_kws_clear_all();
    CHECK(!codol_kws_count() && !codol_kws_corrections(true));
    CHECK(codol_kws_select_profile(1) && !codol_kws_count());
    CHECK(codol_kws_select_profile(0));
}

static void variable_profile(void)
{
    /* A user who can enroll three genuine but variable takes should not
     * need to beat the previous fixed floor on every subsequent attempt. */
    codol_kws_clear_all();
    for (int i=0;i<3;i++) {
        sweep(150+560*i,1150,false);
        CHECK(codol_kws_train(pcm,N));
    }
    float base=codol_kws_threshold();
    CHECK(base>=0.64f && base<0.74f);
    CHECK(fabsf(base-(codol_kws_consistency()-0.035f))<0.00001f);
    float score;
    for (int trial=0;trial<10;trial++) {
        sweep(890+trial,670+trial,false);
        CHECK(codol_kws_match(pcm,N,&score) && score<0.74f);
        CHECK(codol_kws_threshold()==base && !codol_kws_review_used());
        sweep(150,1150,true);
        CHECK(!codol_kws_match(pcm,N,NULL));
    }
    codol_kws_sensitivity(CODOL_STRICT);
    sweep(890,670,false);
    CHECK(!codol_kws_match(pcm,N,NULL));
    codol_kws_clear_all();
}

int main(void)
{
    codol_kws_clear();
    codol_kws_sensitivity(CODOL_AUTO);
    sweep(150,1150,false);
    for (int i = 0; i < CODOL_KWS_MAX_TAKES; ++i) CHECK(codol_kws_train(pcm,N));
    size_t len = codol_kws_export(before,sizeof before);
    CHECK(len);
    corroboration();
    CHECK(codol_kws_export(after,sizeof after) == len && !memcmp(before,after,len));
    CHECK(codol_kws_import(before,len) && !codol_kws_can_review());
    CHECK(!codol_kws_corrections(true) && !codol_kws_corrections(false));
    retention();
    profiles();
    variable_profile();
    codol_kws_clear();
    CHECK(!codol_kws_corrections(true) && !codol_kws_corrections(false));
    puts("Correcciones de sesión, corroboración y retención OK");
    return EXIT_SUCCESS;
}
