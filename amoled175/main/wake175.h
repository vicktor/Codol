#pragma once
#include <stddef.h>
#include <stdint.h>
enum { WAKE_HOLA, WAKE_CODOL, WAKE_OTHER };
int wake175_detect(const int16_t *pcm,size_t n,float *score,float cutoff);
int wake175_predict(const int16_t *pcm, size_t count, float *confidence);
