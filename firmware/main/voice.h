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
