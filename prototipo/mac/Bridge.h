#pragma once
#include "../../firmware/main/face.h"
#include "../../firmware/main/letters.h"
#include "../../firmware/main/viseme.h"
#include "../../firmware/main/kws.h"
#include "../../amoled175/main/wake175.h"
#include "../../amoled175/main/buttons175.h"
#include "../../amoled175/main/motion175.h"
#include "../../amoled175/main/gravity175.h"

/* Process the first utterance exactly as the board, keeping Swift away from the
   2D C buffer in vad_t. The caller owns PCM and decides when to stop. */
size_t codol_segment(const void *bytes, size_t byte_count, int16_t *out, size_t capacity, bool flush);
size_t codol_question(const void *bytes, size_t byte_count, int16_t *out, size_t capacity, bool flush);

/* Continuous listening. The caller retains the byte suffix after consumed.
   The same output array must be supplied until an utterance completes. */
void codol_stream_reset(void);
size_t codol_stream_feed(const void *bytes, size_t length, int16_t *out, size_t capacity, size_t *consumed);

#include "Acoustic.h"
