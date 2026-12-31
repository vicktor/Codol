#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include "esp_err.h"
#include "face.h"
esp_err_t voice_query(const int16_t *input, size_t frames, int16_t *output, size_t *capacity_frames);
/* Optional visual hint, never a command. PELUSA_GESTURES means no hint,
 * including missing, duplicate or unrecognised headers and failed requests. */
enum pelusa_gesture voice_gesture_parse(const char *header);
esp_err_t voice_query_gesture(const int16_t *input, size_t frames, int16_t *output,
                              size_t *capacity_frames, enum pelusa_gesture *gesture);
typedef struct {
    bool valid, partial;
    unsigned events, emails;
    char first[5]; /* local HHMM, or ---- when there are no upcoming appointments */
} voice_day_t;
bool voice_day_parse(const char *header, voice_day_t *day);
/* No microphone data. POST to the sibling /summary route. On success
 * capacity_frames becomes the length of the 16 kHz mono PCM response.
 * A missing or malformed X-Codol-Day leaves day->valid false, preserving audio.
 * ESP_ERR_NOT_SUPPORTED means personal mode is off or the route is missing. */
esp_err_t voice_summary(int16_t *output, size_t *capacity_frames, voice_day_t *day);

/* Còdol OS 0.2. The caller owns the turn and both callbacks. They run
 * synchronously on the calling task. Keep cancellation cheap and latched.
 * play gets contiguous 16 kHz PCM in blocks of at most 3200 frames.
 * On failure or cancellation after first, close the speaker even if last
 * was never delivered. A NULL play buffers the entire answer before
 * shutting down Wi-Fi, the recommended path on battery power. */
typedef struct {
    char id[33],preview[109],kind[16];
} voice_action_t;
typedef struct {
    uint8_t provider, voice, style, personal;
    bool followup;
    bool (*cancel)(void);
    esp_err_t (*play)(const int16_t *, size_t, bool first, bool last);
    bool assistant, memory;
    uint8_t persona;
    voice_action_t *action;
} voice_options_t;
/* Only after fresh physical approval. No retry on an uncertain outcome. */
esp_err_t voice_approve(const char *id,char out[109],const voice_options_t *opt);
enum { VOICE_CALENDAR=1, VOICE_EMAIL=2, VOICE_DICTATION_BYTES=192 };
esp_err_t voice_turn(const int16_t *in,size_t n,int16_t *out,size_t *max,
                     enum pelusa_gesture *hint,const voice_options_t *opt);
esp_err_t voice_digest(int16_t *out,size_t *max,voice_day_t *day,const voice_options_t *opt);
/* cap includes NUL. Only printable ASCII, no truncation, no tools. */
esp_err_t voice_dictate(const int16_t *in,size_t n,char *out,size_t cap,const voice_options_t *opt);
void voice_forget(void);
bool voice_goodbye(void);
uint32_t voice_latency_ms(void);
int voice_http_status(void);
const char *voice_phase(void);
