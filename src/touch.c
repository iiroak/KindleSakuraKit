// SPDX-License-Identifier: GPL-3.0-only
#define _POSIX_C_SOURCE 200809L
#include "sk_touch.h"

#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* On 32-bit musl (64-bit time_t), struct input_event is 24 bytes, whereas the
 * Linux armv7l kernel writes 16-byte events with two unsigned longs. */
typedef struct sk_kinput_event {
    unsigned long sec;
    unsigned long usec;
    uint16_t type;
    uint16_t code;
    int32_t value;
} sk_kinput_event;
_Static_assert(sizeof(sk_kinput_event) == 2 * sizeof(unsigned long) + 8,
               "Linux input_event wire size");

enum { SK_MT_SLOTS = 2 };

typedef struct mt_slot {
    int32_t tracking_id;
    int32_t raw_x;
    int32_t raw_y;
    uint64_t active_id;
    uint8_t active;
    uint8_t pending_down;
    uint8_t pending_up;
    uint8_t dirty;
} mt_slot;

struct sk_touch {
    int fd;
    sk_touch_info info;
    int current_slot;
    uint64_t next_id;
    mt_slot slots[SK_MT_SLOTS];
    sk_kinput_event pending[16];
    size_t pending_pos;
    size_t pending_count;
};

static uint64_t now_monotonic_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000L);
}

static int bit_is_set(const unsigned long *arr, unsigned bit)
{
    return (arr[bit / (sizeof(unsigned long) * 8u)] &
            (1UL << (bit % (sizeof(unsigned long) * 8u)))) != 0;
}

static int probe_device(const char *path, uint32_t screen_w, uint32_t screen_h,
                        sk_touch_info *out_info, int *out_score)
{
    int fd = open(path, O_RDONLY | O_NONBLOCK);
    if (fd < 0) return -1;

    unsigned long abs_bits[(ABS_MAX / (sizeof(unsigned long) * 8u)) + 1u];
    memset(abs_bits, 0, sizeof abs_bits);
    if (ioctl(fd, EVIOCGBIT(EV_ABS, sizeof abs_bits), abs_bits) < 0 ||
        !bit_is_set(abs_bits, ABS_MT_POSITION_X) ||
        !bit_is_set(abs_bits, ABS_MT_POSITION_Y)) {
        close(fd);
        return -1;
    }

    struct input_absinfo ax, ay;
    if (ioctl(fd, EVIOCGABS(ABS_MT_POSITION_X), &ax) < 0 ||
        ioctl(fd, EVIOCGABS(ABS_MT_POSITION_Y), &ay) < 0 ||
        ax.maximum <= ax.minimum || ay.maximum <= ay.minimum) {
        close(fd);
        return -1;
    }

    sk_touch_info info = {
        .screen_w = screen_w,
        .screen_h = screen_h,
        .min_x = ax.minimum,
        .max_x = ax.maximum,
        .min_y = ay.minimum,
        .max_y = ay.maximum,
    };
    (void)ioctl(fd, EVIOCGNAME(sizeof info.name - 1u), info.name);
    info.name[sizeof info.name - 1u] = '\0';
    snprintf(info.path, sizeof info.path, "%s", path);

    int score = 1;
    unsigned long prop_bits[(INPUT_PROP_MAX / (sizeof(unsigned long) * 8u)) + 1u];
    memset(prop_bits, 0, sizeof prop_bits);
    if (ioctl(fd, EVIOCGPROP(sizeof prop_bits), prop_bits) >= 0 &&
        bit_is_set(prop_bits, INPUT_PROP_DIRECT))
        score += 2;
    if (!strcmp(info.name, "pt_mt")) score += 4;

    if (out_info) *out_info = info;
    if (out_score) *out_score = score;
    return fd;
}

sk_touch *sk_touch_open(const char *dev_path, uint32_t screen_w, uint32_t screen_h)
{
    if (!screen_w || !screen_h || screen_w > 65536u || screen_h > 65536u) return NULL;
    int best_fd = -1;
    int best_score = 0;
    sk_touch_info best_info = {0};

    if (dev_path && *dev_path) {
        best_fd = probe_device(dev_path, screen_w, screen_h, &best_info, &best_score);
    } else {
        for (int i = 0; i < 16; ++i) {
            char path[32];
            snprintf(path, sizeof path, "/dev/input/event%d", i);
            sk_touch_info info = {0};
            int score = 0;
            int fd = probe_device(path, screen_w, screen_h, &info, &score);
            if (fd < 0) continue;
            if (score > best_score) {
                if (best_fd >= 0) close(best_fd);
                best_fd = fd;
                best_score = score;
                best_info = info;
            } else {
                close(fd);
            }
        }
    }
    if (best_fd < 0) return NULL;

    sk_touch *t = calloc(1, sizeof(*t));
    if (!t) {
        close(best_fd);
        return NULL;
    }
    t->fd = best_fd;
    t->info = best_info;
    t->next_id = 1;

    /* Linux MT Type B suppresses unchanged axis values across touches.
     * Seed initial slot coordinates from EVIOCGABS / EVIOCGMTSLOTS. */
    struct input_absinfo cur_x, cur_y;
    if (ioctl(best_fd, EVIOCGABS(ABS_MT_POSITION_X), &cur_x) == 0 &&
        ioctl(best_fd, EVIOCGABS(ABS_MT_POSITION_Y), &cur_y) == 0) {
        for (int i = 0; i < SK_MT_SLOTS; ++i) {
            t->slots[i].raw_x = cur_x.value;
            t->slots[i].raw_y = cur_y.value;
        }
    }
#ifdef EVIOCGMTSLOTS
    struct {
        uint32_t code;
        int32_t values[SK_MT_SLOTS];
    } req;
    memset(&req, 0, sizeof req);
    req.code = ABS_MT_POSITION_X;
    if (ioctl(best_fd, EVIOCGMTSLOTS(sizeof req), &req) == 0) {
        for (int i = 0; i < SK_MT_SLOTS; ++i) t->slots[i].raw_x = req.values[i];
    }
    memset(&req, 0, sizeof req);
    req.code = ABS_MT_POSITION_Y;
    if (ioctl(best_fd, EVIOCGMTSLOTS(sizeof req), &req) == 0) {
        for (int i = 0; i < SK_MT_SLOTS; ++i) t->slots[i].raw_y = req.values[i];
    }
#endif
    return t;
}

sk_touch *sk_touch_create_virtual(const sk_touch_info *info)
{
    if (!info || !info->screen_w || !info->screen_h ||
        info->screen_w > 65536u || info->screen_h > 65536u ||
        info->max_x <= info->min_x || info->max_y <= info->min_y)
        return NULL;
    sk_touch *t = calloc(1, sizeof(*t));
    if (!t) return NULL;
    t->fd = -1;
    t->info = *info;
    t->next_id = 1;
    return t;
}

sk_touch *sk_touch_from_fd(int fd, const sk_touch_info *info)
{
    if (fd < 0) return NULL;
    sk_touch *t = sk_touch_create_virtual(info);
    if (!t) return NULL;
    t->fd = fd;
    return t;
}

void sk_touch_close(sk_touch *t)
{
    if (!t) return;
    if (t->fd >= 0) close(t->fd);
    free(t);
}

int sk_touch_fd(const sk_touch *t)
{
    return t ? t->fd : -1;
}

int sk_touch_info_get(const sk_touch *t, sk_touch_info *out)
{
    if (!t || !out) return SK_INVALID;
    *out = t->info;
    return SK_OK;
}

int sk_touch_set_transform(sk_touch *t, int swap_xy, int flip_x, int flip_y)
{
    if (!t) return SK_INVALID;
    t->info.swap_xy = swap_xy ? 1 : 0;
    t->info.flip_x = flip_x ? 1 : 0;
    t->info.flip_y = flip_y ? 1 : 0;
    return SK_OK;
}

static int32_t scale_axis(int32_t val, int32_t lo, int32_t hi, uint32_t extent, int flip)
{
    if (val < lo) val = lo;
    if (val > hi) val = hi;
    uint64_t span = (uint64_t)((int64_t)hi - (int64_t)lo);
    uint64_t pos = (uint64_t)((int64_t)val - (int64_t)lo);
    uint32_t out = extent > 1u
                       ? (uint32_t)((pos * (uint64_t)(extent - 1u) + span / 2u) / span)
                       : 0u;
    if (flip && extent > 1u) out = (extent - 1u) - out;
    return (int32_t)out;
}

static void map_point(const sk_touch_info *info, int32_t rx, int32_t ry,
                      int32_t *ox, int32_t *oy)
{
    int32_t nx, ny;
    if (info->swap_xy) {
        nx = scale_axis(ry, info->min_y, info->max_y, info->screen_w, info->flip_x);
        ny = scale_axis(rx, info->min_x, info->max_x, info->screen_h, info->flip_y);
    } else {
        nx = scale_axis(rx, info->min_x, info->max_x, info->screen_w, info->flip_x);
        ny = scale_axis(ry, info->min_y, info->max_y, info->screen_h, info->flip_y);
    }
    *ox = nx;
    *oy = ny;
}

static int flush_slots(sk_touch *t, sk_input *inp, uint64_t ms, sk_gesture *out)
{
    int emitted = SK_IDLE;
    for (int i = 0; i < SK_MT_SLOTS; ++i) {
        mt_slot *sl = &t->slots[i];
        int32_t sx = 0, sy = 0;
        map_point(&t->info, sl->raw_x, sl->raw_y, &sx, &sy);
        if (sl->pending_up) {
            sl->pending_up = 0;
            sl->pending_down = 0;
            sl->dirty = 0;
            if (sl->active) {
                sk_gesture g;
                int rc = sk_input_feed(inp, SK_INPUT_UP, sl->active_id, sx, sy, ms, &g);
                sl->active = 0;
                if (rc == SK_OK) {
                    *out = g;
                    emitted = SK_OK;
                }
            }
        } else if (sl->pending_down) {
            sl->pending_down = 0;
            sl->dirty = 0;
            if (!sl->active) {
                sl->active = 1;
                sl->active_id = t->next_id++;
                if (!sl->active_id) sl->active_id = t->next_id++;
                sk_gesture g;
                int rc = sk_input_feed(inp, SK_INPUT_DOWN, sl->active_id, sx, sy, ms, &g);
                if (rc == SK_OK) {
                    *out = g;
                    emitted = SK_OK;
                }
            }
        } else if (sl->dirty && sl->active) {
            sl->dirty = 0;
            sk_gesture g;
            int rc = sk_input_feed(inp, SK_INPUT_MOVE, sl->active_id, sx, sy, ms, &g);
            if (rc == SK_OK) {
                *out = g;
                emitted = SK_OK;
            }
        }
    }
    return emitted;
}

int sk_touch_feed_raw(sk_touch *t, sk_input *inp, uint16_t type, uint16_t code,
                      int32_t value, uint64_t ms, sk_gesture *out)
{
    if (!t || !inp || !out) return SK_INVALID;
    *out = (sk_gesture){0};

    if (type == EV_ABS) {
        if (code == ABS_MT_SLOT) {
            t->current_slot = value;
            return SK_IDLE;
        }
        if (t->current_slot < 0 || t->current_slot >= SK_MT_SLOTS) return SK_IDLE;
        mt_slot *sl = &t->slots[t->current_slot];
        if (code == ABS_MT_TRACKING_ID) {
            if (value < 0) {
                if (sl->active || sl->pending_down) sl->pending_up = 1;
                sl->tracking_id = -1;
            } else {
                sl->tracking_id = value;
                if (!sl->active) sl->pending_down = 1;
            }
        } else if (code == ABS_MT_POSITION_X) {
            sl->raw_x = value;
            sl->dirty = 1;
        } else if (code == ABS_MT_POSITION_Y) {
            sl->raw_y = value;
            sl->dirty = 1;
        }
        return SK_IDLE;
    }

    if (type == EV_SYN) {
        if (code == SYN_DROPPED) {
            t->pending_pos = 0;
            t->pending_count = 0;
            for (int i = 0; i < SK_MT_SLOTS; ++i)
                memset(&t->slots[i], 0, sizeof(t->slots[i]));
            return sk_input_feed(inp, SK_INPUT_CANCEL, 0, 0, 0, ms, out);
        }
        if (code == SYN_REPORT)
            return flush_slots(t, inp, ms, out);
    }
    return SK_IDLE;
}

int sk_touch_poll(sk_touch *t, sk_input *inp, uint32_t timeout_ms, sk_gesture *out)
{
    if (!t || !inp || !out || t->fd < 0) return SK_INVALID;
    *out = (sk_gesture){0};

    uint64_t start_ms = now_monotonic_ms();
    uint64_t deadline = timeout_ms == UINT32_MAX ? UINT64_MAX : start_ms + timeout_ms;

    for (;;) {
        uint64_t now = now_monotonic_ms();
        while (t->pending_pos < t->pending_count) {
            sk_kinput_event ev = t->pending[t->pending_pos++];
            int rc = sk_touch_feed_raw(t, inp, ev.type, ev.code, ev.value, now, out);
            if (rc == SK_OK) return SK_OK;
        }
        t->pending_pos = 0;
        t->pending_count = 0;

        uint32_t in_wait = sk_input_timeout(inp, now);
        uint32_t rem = UINT32_MAX;
        if (deadline != UINT64_MAX)
            rem = now >= deadline ? 0u : (uint32_t)(deadline - now);
        uint32_t wait = in_wait < rem ? in_wait : rem;

        struct pollfd pfd = {.fd = t->fd, .events = POLLIN};
        int poll_ms = wait == UINT32_MAX ? -1 : (wait > (uint32_t)INT32_MAX ? INT32_MAX : (int)wait);
        int pr = poll(&pfd, 1, poll_ms);
        if (pr < 0) {
            if (errno == EINTR) continue;
            return SK_BACKEND;
        }
        now = now_monotonic_ms();
        if (pr == 0) {
            if (in_wait != UINT32_MAX && sk_input_timeout(inp, now) == 0u) {
                int rc = sk_input_feed(inp, SK_INPUT_TICK, 0, 0, 0, now, out);
                if (rc == SK_OK) return SK_OK;
            }
            if (deadline != UINT32_MAX && now >= deadline) return SK_IDLE;
            continue;
        }
        if (pfd.revents & POLLIN) {
            ssize_t n = read(t->fd, t->pending, sizeof t->pending);
            if (n < 0) {
                if (errno == EAGAIN || errno == EINTR) continue;
                return SK_BACKEND;
            }
            t->pending_pos = 0;
            t->pending_count = (size_t)n / sizeof(t->pending[0]);
        }
    }
}
