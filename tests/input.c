// SPDX-License-Identifier: GPL-3.0-only
#include "sk_input.h"
#undef NDEBUG
#include <assert.h>

/* A test specifies the expected gesture, SK_IDLE is represented by NONE. */
static sk_gesture step(sk_input *s, int action, uint64_t id, int32_t x, int32_t y,
                       uint64_t ms, int expected)
{
    sk_gesture g = {.type = -1};
    int status = sk_input_feed(s, action, id, x, y, ms, &g);
    if (expected == SK_INVALID) {
        assert(status == SK_INVALID && g.type == SK_GESTURE_NONE);
    } else {
        assert(status == (expected ? SK_OK : SK_IDLE));
        assert(g.type == expected);
        if (expected && expected != SK_GESTURE_CANCEL) {
            assert(g.x >= 0 && g.y >= 0 && g.x <= 65535 && g.y <= 65535);
            assert(g.scale_milli > 0);
        }
    }
    return g;
}

static void holds_and_taps(void)
{
    sk_input *s = sk_input_create(NULL);
    assert(s && sk_input_timeout(s, 0) == UINT32_MAX);
    step(s, SK_INPUT_DOWN, 8, 50, 70, 2000, SK_GESTURE_NONE);
    assert(sk_input_timeout(s, 2000) == 500);
    step(s, SK_INPUT_MOVE, 8, 38, 70, 2498, SK_GESTURE_NONE);
    assert(sk_input_timeout(s, 2499) == 1 && sk_input_timeout(s, 2500) == 0);
    sk_gesture g = step(s, SK_INPUT_UP, 8, 38, 70, 2499, SK_GESTURE_TAP);
    assert(g.x == 38 && g.y == 70 && g.dx == -12 && !g.dy && g.scale_milli == 1000);
    step(s, SK_INPUT_DOWN, 8, 1, 2, 2600, SK_GESTURE_NONE);
    step(s, SK_INPUT_TICK, 0, 0, 0, 3099, SK_GESTURE_NONE);
    step(s, SK_INPUT_TICK, 0, 0, 0, 3100, SK_GESTURE_HOLD);
    assert(sk_input_timeout(s, 3100) == UINT32_MAX);
    step(s, SK_INPUT_TICK, 0, 0, 0, 3600, SK_GESTURE_NONE);
    step(s, SK_INPUT_MOVE, 8, 119, 2, 3605, SK_GESTURE_NONE);
    step(s, SK_INPUT_UP, 8, 119, 2, 3610, SK_GESTURE_NONE);
    step(s, SK_INPUT_DOWN, 0, 0, 0, 4000, SK_GESTURE_NONE);
    step(s, SK_INPUT_UP, 0, 0, 0, 4500, SK_GESTURE_HOLD);
    step(s, SK_INPUT_DOWN, 0, 0, 0, 4500, SK_GESTURE_NONE);
    step(s, SK_INPUT_MOVE, 0, 0, 0, 5100, SK_GESTURE_HOLD);
    step(s, SK_INPUT_UP, 0, 0, 0, 5100, SK_GESTURE_NONE);
    sk_input_destroy(s);
}

static void scrolling(void)
{
    sk_input_config cfg = {5, 250, 50, 210};
    sk_input *s = sk_input_create(&cfg);
    assert(s);
    cfg.swipe_px = 500; /* The stream owns a copy. */
    step(s, SK_INPUT_DOWN, 0, 200, 100, 0, SK_GESTURE_NONE);
    step(s, SK_INPUT_MOVE, 0, 197, 96, 10, SK_GESTURE_NONE);
    sk_gesture g = step(s, SK_INPUT_MOVE, 0, 196, 96, 11, SK_GESTURE_PAN);
    assert(g.dx == -4 && g.dy == -4);
    assert(sk_input_timeout(s, 20) == UINT32_MAX);
    step(s, SK_INPUT_MOVE, 0, 196, 96, 15, SK_GESTURE_NONE);
    g = step(s, SK_INPUT_UP, 0, 170, 60, 210, SK_GESTURE_SWIPE);
    assert(g.dx == -30 && g.dy == -40);
    step(s, SK_INPUT_DOWN, 1, 0, 0, 230, SK_GESTURE_NONE);
    step(s, SK_INPUT_UP, 1, 50, 0, 441, SK_GESTURE_PAN_END);
    step(s, SK_INPUT_DOWN, 1, 0, 0, 500, SK_GESTURE_NONE);
    step(s, SK_INPUT_MOVE, 1, 0, 50, 501, SK_GESTURE_PAN);
    step(s, SK_INPUT_UP, 1, 0, 0, 502, SK_GESTURE_PAN_END);
    step(s, SK_INPUT_DOWN, 1, 0, 0, 600, SK_GESTURE_NONE);
    step(s, SK_INPUT_UP, 1, 0, 99, 601, SK_GESTURE_SWIPE);
    sk_input_destroy(s);
}

static void multitouch(void)
{
    sk_input *s = sk_input_create(NULL);
    const uint64_t a = UINT64_MAX, b = 0;
    step(s, SK_INPUT_DOWN, a, 10, 20, 1, SK_GESTURE_NONE);
    sk_gesture g = step(s, SK_INPUT_DOWN, b, 40, 60, 2, SK_GESTURE_PINCH);
    assert(g.scale_milli == 1000 && g.x == 25 && g.y == 40 && !g.dx && !g.dy);
    assert(sk_input_timeout(s, 2) == UINT32_MAX);
    step(s, SK_INPUT_DOWN, 2, 41, 61, 12, SK_INVALID);
    step(s, SK_INPUT_MOVE, 2, 10, 20, 12, SK_INVALID);
    step(s, SK_INPUT_TICK, 0, 0, 0, 600, SK_GESTURE_NONE);
    g = step(s, SK_INPUT_MOVE, b, 70, 100, 700, SK_GESTURE_PINCH);
    assert(g.scale_milli == 2000 && g.x == 40 && g.y == 60 && g.dx == 15 && g.dy == 20);
    step(s, SK_INPUT_MOVE, b, 70, 100, 701, SK_GESTURE_NONE);
    g = step(s, SK_INPUT_UP, a, 55, 80, 702, SK_GESTURE_PINCH_END);
    assert(g.scale_milli == 500);
    step(s, SK_INPUT_MOVE, b, 70, 80, 800, SK_GESTURE_NONE);
    step(s, SK_INPUT_DOWN, a, 70, 80, 801, SK_GESTURE_PINCH);
    g = step(s, SK_INPUT_MOVE, b, 70, 81, 802, SK_GESTURE_PINCH);
    assert(g.scale_milli == 1000);
    g = step(s, SK_INPUT_MOVE, a, 70, 81, 803, SK_GESTURE_PINCH);
    assert(g.scale_milli == 1);
    step(s, SK_INPUT_UP, a, 70, 81, 804, SK_GESTURE_PINCH_END);
    step(s, SK_INPUT_UP, b, 70, 81, 805, SK_GESTURE_NONE);
    step(s, SK_INPUT_DOWN, a, 0, 0, 900, SK_GESTURE_NONE);
    step(s, SK_INPUT_DOWN, b, 1, 0, 901, SK_GESTURE_PINCH);
    g = step(s, SK_INPUT_MOVE, b, 65535, 65535, 902, SK_GESTURE_PINCH);
    assert(g.scale_milli == 92680485);
    step(s, SK_INPUT_CANCEL, 0, 0, 0, 903, SK_GESTURE_CANCEL);
    assert(sk_input_timeout(s, 903) == UINT32_MAX);
    step(s, SK_INPUT_DOWN, b, 0, 0, 904, SK_GESTURE_NONE);
    step(s, SK_INPUT_UP, b, 0, 0, 905, SK_GESTURE_TAP);
    sk_input_destroy(s);
}

static void validation(void)
{
    assert(!sk_input_create(&(sk_input_config){8, 500, 8, 500}));
    assert(!sk_input_create(&(sk_input_config){8, 0, 9, 500}));
    assert(!sk_input_create(&(sk_input_config){8, 500, 65536, 500}));
    assert(!sk_input_create(&(sk_input_config){0, 500, 1, UINT32_MAX}));
    assert(sk_input_timeout(NULL, 0) == UINT32_MAX);
    sk_input_destroy(NULL);
    step(NULL, SK_INPUT_DOWN, 0, 0, 0, 0, SK_INVALID);
    sk_input *s = sk_input_create(NULL);
    assert(sk_input_feed(s, SK_INPUT_DOWN, 0, 0, 0, 0, NULL) == SK_INVALID);
    step(s, SK_INPUT_CANCEL, 0, 0, 0, 0, SK_GESTURE_NONE);
    step(s, SK_INPUT_MOVE, 1, 0, 0, 1, SK_INVALID);
    step(s, SK_INPUT_DOWN, 1, INT32_MIN, 1, 1, SK_INVALID);
    step(s, SK_INPUT_DOWN, 1, 0, 65536, 1, SK_INVALID);
    step(s, SK_INPUT_DOWN, 1, 0, 0, 100, SK_GESTURE_NONE);
    step(s, SK_INPUT_DOWN, 1, 2, 2, 500, SK_INVALID);
    step(s, SK_INPUT_UP, 2, 0, 0, 500, SK_INVALID);
    step(s, SK_INPUT_MOVE, 1, 99, 0, 99, SK_INVALID);
    step(s, -1, 1, 1, 1, 800, SK_INVALID);
    step(s, SK_INPUT_UP, 1, 0, 1, 101, SK_GESTURE_TAP);
    step(s, SK_INPUT_DOWN, 1, 0, 1, UINT64_MAX - 499, SK_GESTURE_NONE);
    assert(sk_input_timeout(s, 0) == 500 && sk_input_timeout(s, UINT64_MAX) == 1);
    step(s, SK_INPUT_UP, 1, 0, 1, UINT64_MAX, SK_GESTURE_TAP);
    sk_input_destroy(s);
}

int main(void)
{
    holds_and_taps();
    scrolling();
    multitouch();
    validation();
    return 0;
}
