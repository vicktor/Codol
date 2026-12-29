#include "Bridge.h"
#include "../../firmware/main/vad.h"
#include <string.h>

static size_t first_segment(const void *bytes, size_t byte_count, int16_t *out, size_t capacity, bool flush, bool question) {
    if (!bytes || byte_count % 2 || !out || capacity < FRAME * PRE || byte_count > 256000) return 0;
    vad_t v;
    vad_reset(&v);
    int16_t block[FRAME];
    const uint8_t *input = bytes;
    const size_t frames = (byte_count + (flush ? sizeof(block)-1 : 0)) / sizeof(block);
    for (size_t i = 0; i < frames + (flush ? WAKE_MAX_QUIET : 0); ++i) {
        memset(block, 0, sizeof block);
        if (i < frames) {
            size_t pos = i * sizeof block, left = byte_count - pos;
            memcpy(block, input + pos, left < sizeof block ? left : sizeof block);
        }
        size_t used = (question ? vad_feed : vad_feed_wake)(&v, block, out, capacity);
        if (used) return used;
    }
    return 0;
}

/* Keep codol_segment's original ABI for the Python acoustic tests. */
size_t codol_segment(const void *bytes, size_t length, int16_t *out, size_t capacity, bool flush) {
    return first_segment(bytes, length, out, capacity, flush, false);
}

size_t codol_question(const void *bytes, size_t length, int16_t *out, size_t capacity, bool flush) {
    return first_segment(bytes, length, out, capacity, flush, true);
}

static vad_t stream;

void codol_stream_reset(void) { vad_reset(&stream); }

size_t codol_stream_feed(const void *bytes, size_t length, int16_t *out, size_t capacity, size_t *consumed) {
    if (!consumed) return 0;
    *consumed = 0;
    if (!bytes || !out || capacity < FRAME * PRE || stream.size > capacity) return 0;
    const uint8_t *input = bytes;
    int16_t frame[FRAME];
    while (length - *consumed >= sizeof frame) {
        memcpy(frame, input + *consumed, sizeof frame);
        *consumed += sizeof frame;
        size_t used = vad_feed_wake(&stream, frame, out, capacity);
        if (used) return used;
    }
    return 0;
}
