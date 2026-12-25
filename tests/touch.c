// SPDX-License-Identifier: GPL-3.0-only
#include "sk_touch.h"

#undef NDEBUG
#include <assert.h>
#include <linux/input.h>
#include <stdio.h>

static int feed(sk_touch *t, sk_input *inp, uint16_t type, uint16_t code,
                int32_t val, uint64_t ms, sk_gesture *g)
{
    return sk_touch_feed_raw(t, inp, type, code, val, ms, g);
}

int main(void)
{
    sk_touch_info info = {
        .screen_w = 1272, .screen_h = 1696,
        .min_x = 0, .max_x = 1271,
        .min_y = 0, .max_y = 1695,
    };
    assert(sk_touch_create_virtual(NULL) == NULL);
    sk_touch *t = sk_touch_create_virtual(&info);
    sk_input *inp = sk_input_create(NULL);
    assert(t && inp);
    assert(sk_touch_fd(t) == -1);

    sk_gesture g;
    /* Single tap at center */
    assert(feed(t, inp, EV_ABS, ABS_MT_SLOT, 0, 10, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_TRACKING_ID, 1, 10, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_POSITION_X, 636, 10, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_POSITION_Y, 848, 10, &g) == SK_IDLE);
    assert(feed(t, inp, EV_SYN, SYN_REPORT, 0, 10, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_TRACKING_ID, -1, 60, &g) == SK_IDLE);
    assert(feed(t, inp, EV_SYN, SYN_REPORT, 0, 60, &g) == SK_OK);
    assert(g.type == SK_GESTURE_TAP && g.x == 636 && g.y == 848);

    /* Swipe left */
    assert(feed(t, inp, EV_ABS, ABS_MT_TRACKING_ID, 2, 100, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_POSITION_X, 900, 100, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_POSITION_Y, 800, 100, &g) == SK_IDLE);
    assert(feed(t, inp, EV_SYN, SYN_REPORT, 0, 100, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_POSITION_X, 500, 150, &g) == SK_IDLE);
    assert(feed(t, inp, EV_SYN, SYN_REPORT, 0, 150, &g) == SK_OK && g.type == SK_GESTURE_PAN);
    assert(feed(t, inp, EV_ABS, ABS_MT_TRACKING_ID, -1, 180, &g) == SK_IDLE);
    assert(feed(t, inp, EV_SYN, SYN_REPORT, 0, 180, &g) == SK_OK &&
           g.type == SK_GESTURE_SWIPE && g.dx == -400);

    /* Two-finger pinch */
    assert(feed(t, inp, EV_ABS, ABS_MT_SLOT, 0, 300, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_TRACKING_ID, 3, 300, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_POSITION_X, 400, 300, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_POSITION_Y, 800, 300, &g) == SK_IDLE);
    assert(feed(t, inp, EV_SYN, SYN_REPORT, 0, 300, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_SLOT, 1, 310, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_TRACKING_ID, 4, 310, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_POSITION_X, 600, 310, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_POSITION_Y, 800, 310, &g) == SK_IDLE);
    assert(feed(t, inp, EV_SYN, SYN_REPORT, 0, 310, &g) == SK_OK && g.type == SK_GESTURE_PINCH);
    assert(feed(t, inp, EV_ABS, ABS_MT_POSITION_X, 800, 340, &g) == SK_IDLE);
    assert(feed(t, inp, EV_SYN, SYN_REPORT, 0, 340, &g) == SK_OK &&
           g.type == SK_GESTURE_PINCH && g.scale_milli == 2000);

    /* SYN_DROPPED emits CANCEL */
    assert(feed(t, inp, EV_SYN, SYN_DROPPED, 0, 360, &g) == SK_OK &&
           g.type == SK_GESTURE_CANCEL);

    /* Axis transform (flip_x, flip_y) */
    assert(sk_touch_set_transform(t, 0, 1, 1) == SK_OK);
    assert(feed(t, inp, EV_ABS, ABS_MT_SLOT, 0, 400, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_TRACKING_ID, 5, 400, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_POSITION_X, 100, 400, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_POSITION_Y, 200, 400, &g) == SK_IDLE);
    assert(feed(t, inp, EV_SYN, SYN_REPORT, 0, 400, &g) == SK_IDLE);
    assert(feed(t, inp, EV_ABS, ABS_MT_TRACKING_ID, -1, 430, &g) == SK_IDLE);
    assert(feed(t, inp, EV_SYN, SYN_REPORT, 0, 430, &g) == SK_OK &&
           g.type == SK_GESTURE_TAP && g.x == 1171 && g.y == 1495);

    sk_input_destroy(inp);
    sk_touch_close(t);
    puts("touch tests passed");
    return 0;
}
