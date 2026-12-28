#ifndef CODOL_KWS_H
#define CODOL_KWS_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* PCM signed 16-bit mono at 16 kHz. n counts samples, not bytes.
 * One caller at a time. This module owns one bank of up to three examples.
 * The caller performs segmentation and owns persistence.
 */
#define CODOL_KWS_RATE_HZ    16000
#define CODOL_KWS_MIN_SAMPLES 4800
#define CODOL_KWS_MAX_SAMPLES 32000
#define CODOL_KWS_MAX_TAKES  3
#define CODOL_KWS_MAX_BLOB   4767
#ifndef CODOL_KWS_THRESHOLD
#define CODOL_KWS_THRESHOLD 0.84f
#endif

/* Fails without changing the bank for poor input or a full bank. */
bool codol_kws_train(const int16_t *pcm, size_t n);
/* Optional score is a similarity in [0,1], not a probability. */
bool codol_kws_match(const int16_t *pcm, size_t n, float *score);
int codol_kws_count(void);
void codol_kws_clear(void);
/* A NULL destination queries exact size. A short buffer returns 0 unchanged. */
size_t codol_kws_export(void *dst, size_t cap);
/* Accepts only a complete, valid blob. Failure keeps previous examples. */
bool codol_kws_import(const void *src, size_t len);

#ifdef __cplusplus
}
#endif
#endif
