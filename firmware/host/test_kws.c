/* Host-only regression suite. No speech data or hardware required. */
#include "../main/kws.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(test) do { if (!(test)) { \
    fprintf(stderr, "Fallo en la línea %d, %s\n", __LINE__, #test); \
    exit(EXIT_FAILURE); } } while (0)

static int16_t pcm[CODOL_KWS_MAX_SAMPLES];
static uint8_t blob[CODOL_KWS_MAX_BLOB + 1], copy[CODOL_KWS_MAX_BLOB + 1];
static uint32_t rng = 5831;

static float noise(void)
{
    rng = 1664525u * rng + 1013904223u;
    return (float)(rng >> 8) * (2.0f / 16777216.0f) - 1.0f;
}

/* Moving harmonics and resonances. These are unrelated to any actual word. */
static size_t token(int kind, int samples, int pad, double pitch, double gain, double fuzz)
{
    static const double f1[] = {270, 640, 790, 520, 360, 410};
    static const double f2[] = {2700, 1700, 1250, 900, 2000, 2750};
    static const double g1[] = {800, 360, 280, 520, 760, 550};
    static const double g2[] = {1200, 2250, 2590, 2110, 1520, 980};
    CHECK(samples + 2*pad <= CODOL_KWS_MAX_SAMPLES);
    memset(pcm, 0, sizeof pcm);
    double phase = 0.0;
    for (int i = 0; i < samples; ++i) {
        double t = (double)i / samples;
        double pos = 5 * (kind == 1 ? 1-t : t);
        int j = (int)pos;
        if (j > 4) j = 4;
        double part = pos - j;
        const double *a = kind == 2 ? g1 : f1, *b = kind == 2 ? g2 : f2;
        double u = a[j] + part*(a[j+1] - a[j]);
        double v = b[j] + part*(b[j+1] - b[j]);
        double freq = pitch * (1.0 + 0.07*sin(8*t));
        phase += 6.28318530718 * freq / CODOL_KWS_RATE_HZ;
        double signal = 0.0;
        for (int h = 1; h <= 24; ++h) {
            double x = (freq*h-u)/130.0, y = (freq*h-v)/190.0;
            signal += (exp(-x*x) + 0.48*exp(-y*y)) * sin(h*phase);
        }
        double envelope = 0.7 + 0.3*cos(18*t);
        pcm[pad+i] = (int16_t)(gain * envelope * signal + fuzz*noise());
    }
    return (size_t)(samples + 2*pad);
}

static void evaluate(const char *label, size_t n, bool expected)
{
    float s = -1;
    bool ok = codol_kws_match(pcm, n, &s);
    printf("%-42s %.4f  %s\n", label, (double)s, ok ? "sí" : "no");
    CHECK(s >= 0.0f && s <= 1.0f);
    CHECK(ok == expected);
}

/* Optional offline evaluation of local s16le mono/16 kHz clips. */
static size_t read_clip(const char *file)
{
    FILE *h = fopen(file, "rb");
    if (!h) return 0;
    size_t n = 0;
    int lo;
    while ((lo = fgetc(h)) != EOF) {
        int hi = fgetc(h);
        if (hi == EOF || n >= CODOL_KWS_MAX_SAMPLES) {
            n = 0;
            break;
        }
        int v = lo | (hi << 8);
        pcm[n++] = (int16_t)(v >= 32768 ? v - 65536 : v);
    }
    if (ferror(h)) n = 0;
    fclose(h);
    return n >= CODOL_KWS_MIN_SAMPLES ? n : 0;
}

static int clips(int argc, char **argv)
{
    if (argc < 5) {
        fprintf(stderr, "Uso opcional: %s toma1.pcm toma2.pcm toma3.pcm prueba.pcm [...]\n", argv[0]);
        return EXIT_FAILURE;
    }
    codol_kws_clear();
    for (int i = 1; i < argc; ++i) {
        size_t n = read_clip(argv[i]);
        if (!n || (i <= 3 && !codol_kws_train(pcm, n))) {
            if (n) {
                fprintf(stderr, "Alta rechazada %s, motivo %d, similitud %.4f, umbral %.4f\n",
                        argv[i], (int)codol_kws_last_reason(), (double)codol_kws_last_score(),
                        (double)codol_kws_last_cutoff());
            } else fprintf(stderr, "No se pudo leer %s\n", argv[i]);
            return EXIT_FAILURE;
        }
        if (i > 3) {
            float score;
            bool match = codol_kws_match(pcm, n, &score);
            printf("%s\t%.5f\t%s\n", argv[i], (double)score, match ? "sí" : "no");
        }
    }
    codol_kws_clear();
    return EXIT_SUCCESS;
}

static void refresh_crc(uint8_t *p, size_t len)
{
    uint32_t v = UINT32_MAX;
    for (size_t i = 0; i < len-4; ++i) {
        v ^= p[i];
        for (int j = 0; j < 8; ++j)
            v = (v >> 1) ^ ((v & 1u) ? UINT32_C(0xedb88320) : 0u);
    }
    v = ~v;
    for (int j = 0; j < 4; ++j) p[len-4+(size_t)j] = (uint8_t)(v >> (8*j));
}

static void expect_reason(enum codol_kws_reason expected)
{
    CHECK(codol_kws_last_reason() == expected);
    CHECK(codol_kws_last_score() == -1.0f && codol_kws_last_cutoff() == -1.0f);
}

/* Never let a first bad recording silently anchor the profile or replace
 * it on the basis of a single contradictory example. */
static void enrollment(void)
{
    codol_kws_clear();
    CHECK(!codol_kws_match(pcm, 16000, NULL));
    expect_reason(CODOL_KWS_EMPTY);
    CHECK(!codol_kws_train(NULL, 16000));
    expect_reason(CODOL_KWS_LENGTH);
    memset(pcm, 0, sizeof pcm);
    CHECK(!codol_kws_train(pcm, 16000));
    expect_reason(CODOL_KWS_QUIET);
    pcm[7000] = 20000;
    CHECK(!codol_kws_train(pcm, 16000));
    expect_reason(CODOL_KWS_SHORT_VOICE);
    for (int i = 0; i < 16000; ++i) pcm[i] = INT16_MAX;
    CHECK(!codol_kws_train(pcm, 16000));
    expect_reason(CODOL_KWS_CLIPPED);
    for (int i = 0; i < 16000; ++i) pcm[i] = (int16_t)(noise() * 6000);
    CHECK(!codol_kws_train(pcm, 16000));
    expect_reason(CODOL_KWS_NO_SPEECH);
    CHECK(!codol_kws_count() && !codol_kws_pending());

    CHECK(codol_kws_train(pcm, token(1, 15000, 0, 140, 3700, 0)));
    expect_reason(CODOL_KWS_OK);
    size_t len = codol_kws_export(blob, sizeof blob);
    CHECK(len > 12);
    CHECK(!codol_kws_train(pcm, token(0, 15000, 0, 140, 3700, 0)));
    CHECK(codol_kws_count() == 1 && codol_kws_pending() && !codol_kws_recovered());
    CHECK(codol_kws_last_reason() == CODOL_KWS_MISMATCH);
    CHECK(codol_kws_last_score() >= 0.0f && codol_kws_last_score() < codol_kws_last_cutoff());
    CHECK(codol_kws_export(copy, sizeof copy) == len && !memcmp(copy, blob, len));
    CHECK(!codol_kws_match(pcm, 15000, NULL));
    CHECK(codol_kws_pending());
    CHECK(codol_kws_import(blob, len) && !codol_kws_pending());
    CHECK(!codol_kws_train(pcm, 15000));
    CHECK(!codol_kws_train(NULL, 0) && codol_kws_pending());
    CHECK(codol_kws_train(pcm, token(0, 16200, 320, 145, 2100, 20)));
    CHECK(codol_kws_recovered() && !codol_kws_pending() && codol_kws_count() == 2);
    CHECK(codol_kws_last_score() >= codol_kws_last_cutoff());
    CHECK(codol_kws_last_cutoff() == 0.72f);
    CHECK(!codol_kws_train(pcm, token(1, 15000, 0, 140, 3700, 0)));
    CHECK(!codol_kws_recovered() && !codol_kws_pending() && codol_kws_count() == 2);
    CHECK(codol_kws_train(pcm, token(0, 14400, 0, 140, 3600, 0)));
    CHECK(codol_kws_count() == 3 && !codol_kws_train(pcm, 14400));
    expect_reason(CODOL_KWS_FULL);
    float score = 0;
    CHECK(codol_kws_match(pcm, 14400, &score));
    CHECK(score == codol_kws_last_score() && codol_kws_last_cutoff() == codol_kws_threshold());
    CHECK(!codol_kws_match(pcm, token(1, 15000, 0, 140, 3700, 0), &score));
    CHECK(codol_kws_last_reason() == CODOL_KWS_MISMATCH && score == codol_kws_last_score());

    /* A retry that agrees with the original keeps it. The previous duration
     * gate rejected this valid pair before comparing any of the spectra. */
    codol_kws_clear();
    CHECK(codol_kws_train(pcm, token(0, 19500, 0, 140, 3200, 0)));
    CHECK(!codol_kws_train(pcm, token(2, 15000, 0, 140, 3200, 0)));
    CHECK(codol_kws_pending());
    CHECK(codol_kws_train(pcm, token(0, 10500, 0, 140, 1800, 8)));
    CHECK(codol_kws_count() == 2 && !codol_kws_pending() && !codol_kws_recovered());
    CHECK(codol_kws_train(pcm, token(0, 14200, 0, 145, 3300, 15)));
    evaluate("Ritmo variable tras el alta", token(0, 12500, 640, 143, 1900, 17), true);
    codol_kws_clear();
    CHECK(!codol_kws_pending() && !codol_kws_recovered());
}

int main(int argc, char **argv)
{
    if (argc > 1) return clips(argc, argv);
    codol_kws_clear();
    CHECK(codol_kws_count() == 0);
    CHECK(!codol_kws_train(NULL, 16000));
    CHECK(!codol_kws_train(pcm, 4799));
    CHECK(!codol_kws_train(pcm, 32001));
    CHECK(!codol_kws_train(pcm, 16000));
    CHECK(!codol_kws_import(NULL, 0));
    CHECK(codol_kws_export(NULL, 0) == 12);
    CHECK(codol_kws_export(blob, sizeof blob) == 12);
    CHECK(codol_kws_import(blob, 12));

    size_t n = token(0, 15200, 400, 140, 3700, 0);
    evaluate("Sin entrenar", n, false);
    CHECK(codol_kws_train(pcm, n));
    CHECK(codol_kws_count() == 1);
    evaluate("Mismo patrón", n, true);
    CHECK(codol_kws_match(pcm, n, NULL));
    evaluate("Menor volumen y silencio en extremos", token(0, 15200, 1610, 140, 950, 0), true);
    evaluate("Ritmo lento y ruido", token(0, 17800, 0, 140, 3400, 45), true);
    evaluate("Ritmo rápido y tono distinto", token(0, 12800, 0, 147, 3200, 25), true);
    evaluate("Resonancias distintas", token(2, 15200, 0, 140, 3700, 0), false);
    evaluate("Secuencia invertida", token(1, 15200, 0, 140, 3700, 0), false);
    evaluate("Duración demasiado corta", token(0, 4800, 0, 140, 3700, 0), false);
    for (int i = 0; i < 16000; ++i) pcm[i] = (int16_t)(noise()*6000);
    evaluate("Ruido blanco", 16000, false);
    for (int i = 0; i < 16000; ++i) pcm[i] = (int16_t)(7000*sin(0.13*i));
    evaluate("Tono estacionario", 16000, false);
    CHECK(!codol_kws_train(pcm, 16000));
    for (int i = 0; i < 16000; ++i) pcm[i] = (i&1) ? INT16_MIN : INT16_MAX;
    CHECK(!codol_kws_train(pcm, 16000));
    memset(pcm, 0, sizeof pcm);
    evaluate("Silencio", 16000, false);

    CHECK(codol_kws_train(pcm, token(0, 12900, 0, 138, 3200, 14)));
    CHECK(codol_kws_train(pcm, token(0, 17700, 0, 145, 3000, 11)));
    CHECK(codol_kws_count() == 3);
    CHECK(!codol_kws_train(pcm, 17700));
    float learned = codol_kws_threshold();
    CHECK(learned >= 0.74f && learned <= 0.785f);
    codol_kws_sensitivity(CODOL_SENSITIVE);
    CHECK(fabsf(codol_kws_threshold()-0.72f) < 0.0001f);
    codol_kws_sensitivity(CODOL_STRICT);
    CHECK(codol_kws_threshold()==CODOL_KWS_THRESHOLD);
    codol_kws_sensitivity(CODOL_AUTO);
    CHECK(codol_kws_threshold()==learned);
    CHECK(codol_kws_match(pcm,17700,NULL) && codol_kws_runner_up()>0.80f);
    size_t len = codol_kws_export(NULL, 0);
    CHECK(len > 12 && len <= CODOL_KWS_MAX_BLOB);
    memset(copy, 0xa5, sizeof copy);
    CHECK(codol_kws_export(copy, len-1) == 0 && copy[0] == 0xa5);
    CHECK(codol_kws_export(blob, len) == len);
    CHECK(!codol_kws_import(blob, len-1));
    CHECK(!codol_kws_import(blob, len+1));
    CHECK(!codol_kws_import(blob, CODOL_KWS_MAX_BLOB+1));
    blob[len/2] ^= 0x40;
    CHECK(!codol_kws_import(blob, len));
    blob[len/2] ^= 0x40;
    /* Malformed payloads with valid checksums exercise the parser too. */
    memcpy(copy, blob, len);
    CHECK(blob[4] == 2);
    copy[4] = 1;
    refresh_crc(copy, len);
    CHECK(!codol_kws_import(copy, len));
    memcpy(copy, blob, len);
    copy[8] = 255;
    refresh_crc(copy, len);
    CHECK(!codol_kws_import(copy, len));
    memcpy(copy, blob, len);
    copy[5] = 2;
    refresh_crc(copy, len);
    CHECK(!codol_kws_import(copy, len));
    memcpy(copy, blob, len);
    memset(copy + len - 20, 0, 16);
    refresh_crc(copy, len);
    CHECK(!codol_kws_import(copy, len));
    /* No bad blob above may change the live templates. */
    CHECK(codol_kws_export(copy, len) == len && !memcmp(copy, blob, len));
    codol_kws_clear();
    CHECK(codol_kws_import(blob, len));
    CHECK(codol_kws_count() == 3);
    CHECK(codol_kws_export(copy, len) == len && !memcmp(copy, blob, len));
    CHECK(fabsf(codol_kws_threshold()-learned)<0.00001f);
    evaluate("Tras restaurar tres tomas", token(0, 15400, 350, 141, 2650, 27), true);
    codol_kws_clear();
    CHECK(codol_kws_train(pcm, token(0, 4800, 0, 140, 4000, 0)));
    codol_kws_clear();
    n = token(0, 32000, 0, 140, 3600, 0);
    for (int i = 0; i < CODOL_KWS_MAX_TAKES; ++i) CHECK(codol_kws_train(pcm, n));
    CHECK(codol_kws_export(blob, sizeof blob) == CODOL_KWS_MAX_BLOB);
    CHECK(codol_kws_import(blob, CODOL_KWS_MAX_BLOB));
    evaluate("Longitud máxima", n, true);
    codol_kws_clear();
    CHECK(codol_kws_count() == 0);
    enrollment();
    puts("Pruebas sintéticas de activación superadas.");
    return 0;
}
