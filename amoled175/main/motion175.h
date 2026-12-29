#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum {
    MOTION_LIFT=1u<<0, MOTION_TABLE=1u<<1, MOTION_MUTE=1u<<2,
    MOTION_UNMUTE=1u<<3, MOTION_SHAKE=1u<<4, MOTION_DOUBLE=1u<<5
};

/* Single owner. Public posture is updated before edge events are returned.
 * Accelerations in mg. +Z up, +X towards the low right edge, +Y towards
 * the low bottom edge. Feed fresh samples at 100–125 Hz using monotonic ms. */
typedef struct {
    bool muted, on_table;
    int tilt_x, tilt_y;

    /* Private filter and transition state. */
    bool started, stable, armed, departing, inclined, down;
    bool impact, blocked;
    int gx, gy, gz, ax, ay, az, px, py, pz;
    unsigned taps, peaks, zone;
    uint32_t previous, settled, departed, flipped;
    uint32_t quiet, impact_at, peak_at, blocked_at;
} motion175_t;

/* from_table only when a wake-on-motion event came from a known flat pose.
 * A prequalified pickup can therefore finish even if boot missed the ramp. */
void motion175_reset(motion175_t *m, bool from_table);
uint32_t motion175_feed(motion175_t *m, uint32_t now_ms, int x, int y, int z);

/* Deterministic acceleration traces for Mac simulation and host tests.
 * Call the same motion175_feed as for real samples. Final pose is held. */
enum {
    DEMO_LIFT, DEMO_LEFT, DEMO_RIGHT, DEMO_SHAKE, DEMO_DOWN,
    DEMO_TABLE, DEMO_DOUBLE, DEMO_UP, DEMO_COUNT
};
void motion175_demo(int which, uint32_t elapsed_ms, int *x, int *y, int *z);

#ifdef __cplusplus
}
#endif
