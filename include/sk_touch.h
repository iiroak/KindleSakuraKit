// SPDX-License-Identifier: GPL-3.0-only
#ifndef SK_TOUCH_H
#define SK_TOUCH_H

#include "sk_input.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sk_touch sk_touch;

typedef struct sk_touch_info {
    uint32_t screen_w;
    uint32_t screen_h;
    int32_t min_x;
    int32_t max_x;
    int32_t min_y;
    int32_t max_y;
    int swap_xy;
    int flip_x;
    int flip_y;
    char name[64];
    char path[64];
} sk_touch_info;

/* Open a Linux evdev multitouch device (NULL auto-detects /dev/input/event0..15). */
sk_touch *sk_touch_open(const char *dev_path, uint32_t screen_w, uint32_t screen_h);
/* Virtual touch translator for deterministic tests without /dev/input. */
sk_touch *sk_touch_create_virtual(const sk_touch_info *info);
/* Wrap an already-open non-blocking fd (e.g. pipe/uinput) for poll(). Takes ownership on success. */
sk_touch *sk_touch_from_fd(int fd, const sk_touch_info *info);
void sk_touch_close(sk_touch *t);

int sk_touch_fd(const sk_touch *t);
int sk_touch_info_get(const sk_touch *t, sk_touch_info *out);
int sk_touch_set_transform(sk_touch *t, int swap_xy, int flip_x, int flip_y);

/* Feed one raw Linux input_event (MT Type B) and emit a gesture on SYN_REPORT/DROPPED. */
int sk_touch_feed_raw(sk_touch *t, sk_input *inp, uint16_t type, uint16_t code,
                      int32_t value, uint64_t ms, sk_gesture *out);

/* Block with poll() up to min(timeout_ms, sk_input_timeout) with 0% idle CPU. */
int sk_touch_poll(sk_touch *t, sk_input *inp, uint32_t timeout_ms, sk_gesture *out);

#ifdef __cplusplus
}
#endif
#endif
