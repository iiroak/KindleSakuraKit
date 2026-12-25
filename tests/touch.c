// SPDX-License-Identifier: GPL-3.0-only
#define _POSIX_C_SOURCE 200809L
#include "sk_touch.h"

#undef NDEBUG
#include <assert.h>
#include <fcntl.h>
#include <linux/input.h>
#include <stdio.h>
#include <unistd.h>

typedef struct wire_ev {
    unsigned long sec;
    unsigned long usec;
    uint16_t type;
    uint16_t code;
    int32_t value;
} wire_ev;

static int feed(sk_touch *t, sk_input *inp, uint16_t type, uint16_t code,
                int32_t val, uint64_t ms, sk_gesture *g)
{
    return sk_touch_feed_raw(t, inp, type, code, val, ms, g);
}

static void emit_ev(int wfd, uint16_t type, uint16_t code, int32_t value)
{
    wire_ev ev = {0, 0, type, code, value};
    assert(write(wfd, &ev, sizeof ev) == (ssize_t)sizeof ev);
}

static void test_poll_pipe(void)
{
    int fds[2];
    assert(pipe(fds) == 0);
    int flags = fcntl(fds[0], F_GETFL, 0);
    assert(flags >= 0 && fcntl(fds[0], F_SETFL, flags | O_NONBLOCK) == 0);

    sk_touch_info info = {
        .screen_w = 1272, .screen_h = 1696,
        .min_x = 0, .max_x = 1271,
        .min_y = 0, .max_y = 1695,
    };
    assert(sk_touch_from_fd(-1, &info) == NULL);
    sk_touch *t = sk_touch_from_fd(fds[0], &info);
    sk_input_config cfg = {.slop_px = 12, .hold_ms = 60, .swipe_px = 64, .swipe_ms = 450};
    sk_input *inp = sk_input_create(&cfg);
    assert(t && inp);
    assert(sk_touch_fd(t) == fds[0]);

    /* 1. TAP via pipe + poll() */
    emit_ev(fds[1], EV_ABS, ABS_MT_SLOT, 0);
    emit_ev(fds[1], EV_ABS, ABS_MT_TRACKING_ID, 1);
    emit_ev(fds[1], EV_ABS, ABS_MT_POSITION_X, 636);
    emit_ev(fds[1], EV_ABS, ABS_MT_POSITION_Y, 848);
    emit_ev(fds[1], EV_SYN, SYN_REPORT, 0);
    emit_ev(fds[1], EV_ABS, ABS_MT_TRACKING_ID, -1);
    emit_ev(fds[1], EV_SYN, SYN_REPORT, 0);
    sk_gesture g = {0};
    assert(sk_touch_poll(t, inp, 200, &g) == SK_OK);
    assert(g.type == SK_GESTURE_TAP && g.x == 636 && g.y == 848);

    /* 2. SWIPE with ABS_MT_POSITION_Y omitted (duplicate axis suppression) */
    emit_ev(fds[1], EV_ABS, ABS_MT_TRACKING_ID, 2);
    emit_ev(fds[1], EV_ABS, ABS_MT_POSITION_X, 1017);
    emit_ev(fds[1], EV_SYN, SYN_REPORT, 0);
    emit_ev(fds[1], EV_ABS, ABS_MT_POSITION_X, 254);
    emit_ev(fds[1], EV_SYN, SYN_REPORT, 0);
    emit_ev(fds[1], EV_ABS, ABS_MT_TRACKING_ID, -1);
    emit_ev(fds[1], EV_SYN, SYN_REPORT, 0);
    int got_swipe = 0;
    for (int i = 0; i < 4; ++i) {
        if (sk_touch_poll(t, inp, 200, &g) == SK_OK && g.type == SK_GESTURE_SWIPE) {
            got_swipe = 1;
            break;
        }
    }
    assert(got_swipe && g.x == 254 && g.y == 848 && g.dx == -763);

    /* 3. Timer-driven HOLD when only DOWN arrives */
    emit_ev(fds[1], EV_ABS, ABS_MT_TRACKING_ID, 3);
    emit_ev(fds[1], EV_ABS, ABS_MT_POSITION_X, 200);
    emit_ev(fds[1], EV_ABS, ABS_MT_POSITION_Y, 300);
    emit_ev(fds[1], EV_SYN, SYN_REPORT, 0);
    assert(sk_touch_poll(t, inp, 300, &g) == SK_OK);
    assert(g.type == SK_GESTURE_HOLD && g.x == 200 && g.y == 300);

    sk_input_destroy(inp);
    sk_touch_close(t); /* closes fds[0] */
    assert(close(fds[1]) == 0);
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
    test_poll_pipe();
    puts("touch tests passed");
    return 0;
}
