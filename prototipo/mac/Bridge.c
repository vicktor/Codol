#include "Bridge.h"
#include "../../firmware/main/vad.h"
#include <string.h>

size_t codol_segment(const void *bytes, size_t byte_count, int16_t *out, size_t capacity, bool flush) {
    if (!bytes || byte_count % 2 || !out || capacity < FRAME * PRE || byte_count > 256000) return 0;
    vad_t v;
    vad_reset(&v);
    int16_t block[FRAME];
    const uint8_t *input = bytes;
    const size_t frames = (byte_count + (flush ? sizeof(block)-1 : 0)) / sizeof(block);
    for (size_t i = 0; i < frames + (flush ? WAKE_QUIET : 0); ++i) {
        memset(block, 0, sizeof block);
        if (i < frames) {
            size_t pos = i * sizeof block, left = byte_count - pos;
            memcpy(block, input + pos, left < sizeof block ? left : sizeof block);
        }
        size_t used = vad_feed_wake(&v, block, out, capacity);
        if (used) return used;
    }
    return 0;
}
