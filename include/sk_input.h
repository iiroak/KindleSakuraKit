// SPDX-License-Identifier: GPL-3.0-only
#ifndef SK_INPUT_H
#define SK_INPUT_H

#include "sakurakit.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sk_input sk_input;

typedef struct sk_input_config {
    uint32_t slop_px;  /* Inclusive tap/hold radius, default 12. */
    uint32_t hold_ms;  /* Default 500. */
    uint32_t swipe_px; /* Minimum final displacement, default 64. */
    uint32_t swipe_ms; /* Maximum elapsed time for a swipe, default 450. */
} sk_input_config;

enum {
    SK_INPUT_DOWN = 1, SK_INPUT_MOVE, SK_INPUT_UP, SK_INPUT_TICK, SK_INPUT_CANCEL
};

enum {
    SK_GESTURE_NONE = 0, SK_GESTURE_TAP, SK_GESTURE_HOLD, SK_GESTURE_PAN,
    SK_GESTURE_SWIPE, SK_GESTURE_PAN_END, SK_GESTURE_PINCH, SK_GESTURE_PINCH_END,
    SK_GESTURE_CANCEL
};

typedef struct sk_gesture {
    int type;
    int32_t x, y;   /* Current point or midpoint of both contacts, in pixels. */
    int32_t dx, dy; /* Total displacement from start, not an incremental delta. */
    uint32_t scale_milli; /* Pinch ratio to initial distance. 1000 means 1x. */
} sk_gesture;

/* One context per independent input stream. Pass NULL for defaults.
 * Requires slop_px < swipe_px <= 65535 and durations in [1, UINT32_MAX-1]. */
sk_input *sk_input_create(const sk_input_config *cfg);
void sk_input_destroy(sk_input *s);

/* Monotonic milliseconds. Up to two distinct contact IDs, coordinates
 * 0..65535. TICK and CANCEL ignore ID and coordinates. SK_OK emits one
 * gesture. SK_IDLE emits none. SK_INVALID leaves the stream unchanged. */
int sk_input_feed(sk_input *s, int action, uint64_t id, int32_t x, int32_t y,
                  uint64_t ms, sk_gesture *out);

/* Delay until the next TICK. UINT32_MAX means sleep until external input.
 * This query does not advance the clock or consume a gesture. */
uint32_t sk_input_timeout(const sk_input *s, uint64_t ms);

#ifdef __cplusplus
}
#endif
#endif
