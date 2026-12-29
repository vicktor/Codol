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

/* Diagnostic for the last train or match. Both score and cutoff are -1
 * if no comparison was possible (including the first successful take). */
enum codol_kws_reason {
    CODOL_KWS_OK, CODOL_KWS_LENGTH, CODOL_KWS_CLIPPED, CODOL_KWS_QUIET,
    CODOL_KWS_SHORT_VOICE, CODOL_KWS_NO_SPEECH, CODOL_KWS_MISMATCH,
    CODOL_KWS_FULL, CODOL_KWS_EMPTY, CODOL_KWS_EXCLUDED, CODOL_KWS_WEAK_SUPPORT
};
enum codol_kws_reason codol_kws_last_reason(void);
float codol_kws_last_score(void);
float codol_kws_last_cutoff(void);
/* An inconsistent second take stays provisional in RAM. Two matching new
 * takes can replace an outlying first. Provisional takes are never exported. */
bool codol_kws_pending(void);
bool codol_kws_recovered(void);

/* Fails without changing the bank for poor input or a full bank. */
bool codol_kws_train(const int16_t *pcm, size_t n);
/* Optional score is a similarity in [0,1], not a probability. */
bool codol_kws_match(const int16_t *pcm, size_t n, float *score);
#ifdef CODOL_KWS_EMBEDDED
/* Pool the same preprocessed utterance for a small speaker-independent model. */
bool codol_kws_features(const int16_t *pcm, size_t n, int8_t out[256]);
#endif
/* AUTO compares the three examples. STRICT retains the original threshold.
 * SENSITIVE is for explicit sensitivity tests in the simulator. */
enum codol_sensitivity { CODOL_AUTO, CODOL_STRICT, CODOL_SENSITIVE };
void codol_kws_sensitivity(enum codol_sensitivity mode);
float codol_kws_threshold(void);
/* Median pairwise agreement of the completed profile, -1 if incomplete. */
float codol_kws_consistency(void);
float codol_kws_runner_up(void);
#ifdef CODOL_KWS_INTERACTIVE
/* In-memory corrections for a supervised session. Never serialized. */
bool codol_kws_can_review(void);
bool codol_kws_correct(bool intended);
void codol_kws_discard_review(void);
bool codol_kws_excluded(void);
/* Distinct retained confirmations (true) or exclusions (false), per profile. */
int codol_kws_corrections(bool intended);
/* True when supervision changed the decision on the current reviewable take. */
bool codol_kws_review_used(void);
float codol_kws_comparison_threshold(void);
#endif
int codol_kws_count(void);
void codol_kws_clear(void);
/* A NULL destination queries exact size. A short buffer returns 0 unchanged. */
size_t codol_kws_export(void *dst, size_t cap);
/* Accepts only a complete, valid blob. Failure keeps previous examples. */
bool codol_kws_import(const void *src, size_t len);
#ifdef CODOL_KWS_INTERACTIVE
/* Two independent simulator sessions. Erasing a profile only affects the
 * selected slot. Switching back restores its training and corrections. */
bool codol_kws_select_profile(unsigned index);
void codol_kws_clear_all(void);
/* Both profiles need three takes. Leave the winning profile selected,
 * preferring a hit, then the higher score, then slot 0. Outputs optional.
 * Confirm the intended profile (0 or 1) or reject both (-1) exactly once. */
bool codol_kws_both_ready(void);
bool codol_kws_match_both(const int16_t *pcm, size_t n, float *score, unsigned *which);
bool codol_kws_correct_both(int intended);
#endif

#ifdef __cplusplus
}
#endif
#endif
