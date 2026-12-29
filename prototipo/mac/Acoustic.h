#pragma once
#include <stdint.h>
#include <stddef.h>

enum {
    CODOL_ENCODER_WEIGHTS = 7633152,
    CODOL_AUDIO_BINS = 6, CODOL_AUDIO_LAYERS = 5, CODOL_AUDIO_WIDTH = 384,
    CODOL_AUDIO_FEATURES = CODOL_AUDIO_BINS * CODOL_AUDIO_LAYERS * CODOL_AUDIO_WIDTH
};
int codol_acoustic_mel(const int16_t *pcm, int count, float *mel);
int codol_acoustic_encode(const float *weights, const float *mel, int steps, float *embeddings);
int codol_acoustic_features(const float *weights, const int16_t *pcm, int count, float *features);
int codol_acoustic_expand(const void *src, size_t size, float *out);
