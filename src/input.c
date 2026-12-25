// SPDX-License-Identifier: GPL-3.0-only
#include "sk_input.h"

#include <stdlib.h>

typedef struct {
    int32_t x, y;
} point;

typedef struct {
    uint64_t id;
    point pos;
} contact;

enum phase { EMPTY, PRESSED, PANNING, PINCHING, CONSUMED };

struct sk_input {
    sk_input_config cfg;
    enum phase phase;
    contact a, b;
    point origin;
    uint64_t last_ms, start_ms;
    uint64_t span_squared;
};

sk_input *sk_input_create(const sk_input_config *cfg)
{
    const sk_input_config defaults = {12, 500, 64, 450};
    if (!cfg) cfg = &defaults;
    if (cfg->slop_px >= cfg->swipe_px || cfg->swipe_px > UINT16_MAX ||
        !cfg->hold_ms || cfg->hold_ms == UINT32_MAX ||
        !cfg->swipe_ms || cfg->swipe_ms == UINT32_MAX) return NULL;
    sk_input *s = calloc(1, sizeof(*s));
    if (s) s->cfg = *cfg;
    return s;
}

void sk_input_destroy(sk_input *s) { free(s); }

uint32_t sk_input_timeout(const sk_input *s, uint64_t ms)
{
    if (!s || s->phase != PRESSED) return UINT32_MAX;
    if (ms < s->last_ms) ms = s->last_ms;
    /* Subtract instead of forming an absolute deadline near UINT64_MAX. */
    uint64_t elapsed = ms - s->start_ms;
    return elapsed >= s->cfg.hold_ms ? 0 : s->cfg.hold_ms - (uint32_t)elapsed;
}

static uint64_t squared(point a, point b)
{
    int64_t dx = a.x - b.x, dy = a.y - b.y;
    return (uint64_t)(dx * dx + dy * dy);
}

static point center(const sk_input *s)
{
    return (point){(s->a.pos.x + s->b.pos.x) / 2, (s->a.pos.y + s->b.pos.y) / 2};
}

static int emit(sk_gesture *out, int type, point p, point origin)
{
    *out = (sk_gesture){type, p.x, p.y, p.x - origin.x, p.y - origin.y, 1000};
    return SK_OK;
}

/* Integer square root. The largest squared span times 10^6 fits in 53 bits. */
static uint32_t scale(uint64_t span, uint64_t initial)
{
    if (span == initial) return 1000;
    uint64_t square = span * 1000000 / initial;
    uint64_t low = 0, high = UINT32_MAX;
    while (low + 1 < high) {
        uint64_t mid = (low + high) / 2;
        if (mid * mid <= square) low = mid;
        else high = mid;
    }
    return low ? (uint32_t)low : 1;
}

static int begin(sk_input *s, contact c, sk_gesture *out)
{
    if (s->phase == EMPTY) {
        s->a = c;
        s->origin = c.pos;
        s->start_ms = s->last_ms;
        s->phase = PRESSED;
        return SK_IDLE;
    }
    s->b = c;
    s->phase = PINCHING;
    s->origin = center(s);
    s->span_squared = squared(s->a.pos, s->b.pos);
    return emit(out, SK_GESTURE_PINCH, s->origin, s->origin);
}

static int pinch(sk_input *s, contact *finger, int up, sk_gesture *out)
{
    uint64_t span = squared(s->a.pos, s->b.pos);
    /* Coincident contacts acquire their reference scale on separation. */
    if (!s->span_squared) s->span_squared = span;
    emit(out, up ? SK_GESTURE_PINCH_END : SK_GESTURE_PINCH, center(s), s->origin);
    out->scale_milli = scale(span, s->span_squared);
    if (up) {
        /* A residual finger must not trigger a stray tap or page turn. */
        if (finger == &s->a) s->a = s->b;
        s->phase = CONSUMED;
    }
    return SK_OK;
}

static int one_finger(sk_input *s, int up, sk_gesture *out)
{
    uint64_t distance = squared(s->a.pos, s->origin);
    uint64_t elapsed = s->last_ms - s->start_ms;
    uint64_t slop = s->cfg.slop_px, swipe = s->cfg.swipe_px;
    int type = SK_GESTURE_NONE;
    if (s->phase == PRESSED && distance > slop * slop) s->phase = PANNING;
    if (s->phase == PANNING) {
        if (!up) type = SK_GESTURE_PAN;
        else if (distance >= swipe * swipe && elapsed <= s->cfg.swipe_ms)
            type = SK_GESTURE_SWIPE;
        else type = SK_GESTURE_PAN_END;
    } else if (s->phase == PRESSED) {
        if (elapsed >= s->cfg.hold_ms) {
            s->phase = CONSUMED;
            type = SK_GESTURE_HOLD;
        } else if (up) type = SK_GESTURE_TAP;
    }
    if (up) s->phase = EMPTY;
    return type ? emit(out, type, s->a.pos, s->origin) : SK_IDLE;
}

int sk_input_feed(sk_input *s, int action, uint64_t id, int32_t x, int32_t y,
                  uint64_t ms, sk_gesture *out)
{
    if (!out) return SK_INVALID;
    *out = (sk_gesture){0};
    if (!s || ms < s->last_ms) return SK_INVALID;
    if (action == SK_INPUT_CANCEL || action == SK_INPUT_TICK) {
        s->last_ms = ms;
        if (action == SK_INPUT_TICK)
            return s->phase == PRESSED ? one_finger(s, 0, out) : SK_IDLE;
        if (s->phase == EMPTY) return SK_IDLE;
        s->phase = EMPTY;
        out->type = SK_GESTURE_CANCEL;
        return SK_OK;
    }

    if ((uint32_t)x > UINT16_MAX || (uint32_t)y > UINT16_MAX) return SK_INVALID;
    if (action == SK_INPUT_DOWN) {
        if (s->phase == PINCHING || (s->phase != EMPTY && s->a.id == id))
            return SK_INVALID;
        s->last_ms = ms;
        return begin(s, (contact){id, {x, y}}, out);
    }

    if (s->phase == EMPTY || (action != SK_INPUT_MOVE && action != SK_INPUT_UP))
        return SK_INVALID;
    contact *finger = &s->a;
    if (finger->id != id) {
        if (s->phase != PINCHING || s->b.id != id) return SK_INVALID;
        finger = &s->b;
    }
    s->last_ms = ms;
    int up = action == SK_INPUT_UP;
    if (!up && s->phase != PRESSED && finger->pos.x == x && finger->pos.y == y)
        return SK_IDLE;
    finger->pos = (point){x, y};
    if (s->phase == PINCHING) return pinch(s, finger, up, out);
    return one_finger(s, up, out);
}
