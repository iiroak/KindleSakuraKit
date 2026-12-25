// SPDX-License-Identifier: GPL-3.0-only
#include "sakurakit.h"

#include <stdlib.h>
#include <string.h>

struct sk_surface {
    uint32_t width, height, interval, turns;
    sk_rect dirty, last_area;
    int last_mode;
    int first, busy;
    uint8_t pixels[];
};

uint32_t sk_abi_version(void) { return SK_ABI_VERSION; }
uint32_t sk_width(const sk_surface *s) { return s ? s->width : 0; }
uint32_t sk_height(const sk_surface *s) { return s ? s->height : 0; }
const uint8_t *sk_pixels(const sk_surface *s) { return s ? s->pixels : NULL; }

sk_surface *sk_create(uint32_t width, uint32_t height, uint32_t interval)
{
    if (!width || !height || width > SK_MAX_SURFACE_BYTES / height) return NULL;
    size_t size = (size_t)width * height;
    sk_surface *s = malloc(sizeof(*s) + size);
    if (!s) return NULL;
    *s = (sk_surface){ .width = width, .height = height, .interval = interval,
                       .dirty = {0, 0, width, height}, .first = 1 };
    memset(s->pixels, 255, size);
    return s;
}

void sk_destroy(sk_surface *s)
{
    if (s && !s->busy) free(s);
}

static int64_t smaller(int64_t a, int64_t b) { return a < b ? a : b; }
static int64_t larger(int64_t a, int64_t b) { return a > b ? a : b; }

static sk_rect bounds(int64_t x, int64_t y, int64_t right, int64_t bottom)
{
    if (right <= x || bottom <= y) return (sk_rect){0};
    return (sk_rect){(uint32_t)x, (uint32_t)y, (uint32_t)(right - x), (uint32_t)(bottom - y)};
}

static sk_rect clip(const sk_surface *s, int32_t x, int32_t y, uint32_t w, uint32_t h)
{
    return bounds(larger(x, 0), larger(y, 0), smaller((int64_t)x + w, s->width),
                  smaller((int64_t)y + h, s->height));
}

static void invalidate(sk_surface *s, sk_rect r)
{
    sk_rect d = s->dirty;
    s->dirty = !d.width ? r : bounds(smaller(d.x, r.x), smaller(d.y, r.y),
                                     larger(d.x + d.width, r.x + r.width),
                                     larger(d.y + d.height, r.y + r.height));
}

int sk_reset(sk_surface *s, uint8_t gray)
{
    if (!s) return SK_INVALID;
    if (s->busy) return SK_BUSY;
    size_t size = (size_t)s->width * s->height;
    memset(s->pixels, gray, size);
    s->turns = 0;
    s->dirty = (sk_rect){0, 0, s->width, s->height};
    s->last_area = (sk_rect){0};
    s->last_mode = 0;
    s->first = 1;
    return SK_OK;
}

int sk_fill(sk_surface *s, int32_t x, int32_t y, uint32_t width, uint32_t height,
            uint8_t gray)
{
    if (!s) return SK_INVALID;
    if (s->busy) return SK_BUSY;
    sk_rect r = clip(s, x, y, width, height);
    if (!r.width) return SK_IDLE;
    for (uint32_t row = 0; row < r.height; ++row)
        memset(s->pixels + (size_t)(r.y + row) * s->width + r.x, gray, r.width);
    invalidate(s, r);
    return SK_OK;
}

int sk_fill_diff(sk_surface *s, int32_t x, int32_t y, uint32_t width, uint32_t height,
                 uint8_t gray)
{
    if (!s) return SK_INVALID;
    if (s->busy) return SK_BUSY;
    sk_rect r = clip(s, x, y, width, height);
    if (!r.width) return SK_IDLE;
    uint32_t min_x = UINT32_MAX, min_y = UINT32_MAX, max_x = 0, max_y = 0;
    for (uint32_t row = 0; row < r.height; ++row) {
        uint32_t py = r.y + row;
        uint8_t *dst = s->pixels + (size_t)py * s->width + r.x;
        for (uint32_t col = 0; col < r.width; ++col) {
            if (dst[col] != gray) {
                dst[col] = gray;
                uint32_t px = r.x + col;
                if (px < min_x) min_x = px;
                if (px + 1 > max_x) max_x = px + 1;
                if (py < min_y) min_y = py;
                if (py + 1 > max_y) max_y = py + 1;
            }
        }
    }
    if (!max_x) return SK_IDLE;
    invalidate(s, (sk_rect){min_x, min_y, max_x - min_x, max_y - min_y});
    return SK_OK;
}

int sk_blit(sk_surface *s, int32_t x, int32_t y, uint32_t width, uint32_t height,
            const uint8_t *src, size_t size, uint32_t stride)
{
    if (!s) return SK_INVALID;
    if (s->busy) return SK_BUSY;
    sk_rect r = clip(s, x, y, width, height);
    if (!r.width) return SK_IDLE;
    /* Validate before computing offsets, including on 32-bit targets. */
    if (!src || stride < width || size < width || height - 1 > (size - width) / stride)
        return SK_INVALID;
    size_t offset = (size_t)((int64_t)r.y - y) * stride + (size_t)((int64_t)r.x - x);
    for (uint32_t row = 0; row < r.height; ++row)
        memcpy(s->pixels + (size_t)(r.y + row) * s->width + r.x,
               src + offset + (size_t)row * stride, r.width);
    invalidate(s, r);
    return SK_OK;
}

int sk_blit_diff(sk_surface *s, int32_t x, int32_t y, uint32_t width, uint32_t height,
                 const uint8_t *src, size_t size, uint32_t stride)
{
    if (!s) return SK_INVALID;
    if (s->busy) return SK_BUSY;
    sk_rect r = clip(s, x, y, width, height);
    if (!r.width) return SK_IDLE;
    if (!src || stride < width || size < width || height - 1 > (size - width) / stride)
        return SK_INVALID;
    size_t offset = (size_t)((int64_t)r.y - y) * stride + (size_t)((int64_t)r.x - x);
    uint32_t min_x = UINT32_MAX, min_y = UINT32_MAX, max_x = 0, max_y = 0;
    for (uint32_t row = 0; row < r.height; ++row) {
        uint32_t py = r.y + row;
        uint8_t *dst = s->pixels + (size_t)py * s->width + r.x;
        const uint8_t *in = src + offset + (size_t)row * stride;
        for (uint32_t col = 0; col < r.width; ++col) {
            if (dst[col] != in[col]) {
                dst[col] = in[col];
                uint32_t px = r.x + col;
                if (px < min_x) min_x = px;
                if (px + 1 > max_x) max_x = px + 1;
                if (py < min_y) min_y = py;
                if (py + 1 > max_y) max_y = py + 1;
            }
        }
    }
    if (!max_x) return SK_IDLE;
    invalidate(s, (sk_rect){min_x, min_y, max_x - min_x, max_y - min_y});
    return SK_OK;
}

int sk_present(sk_surface *s, int intent, sk_submit_fn submit, void *user)
{
    if (!s || !submit || intent < SK_UI || intent > SK_CLEAN) return SK_INVALID;
    if (s->busy) return SK_BUSY;
    if (!s->dirty.width && intent != SK_CLEAN) return SK_IDLE;

    int mode = intent;
    if (s->first || (intent == SK_PAGE && s->interval && s->turns == s->interval - 1))
        mode = SK_CLEAN;
    sk_rect area = mode == SK_CLEAN ? (sk_rect){0, 0, s->width, s->height} : s->dirty;
    s->busy = 1;
    int status = submit(user, s->pixels, s->width, &area, mode);
    s->busy = 0;
    if (status) return SK_BACKEND;

    s->last_area = area;
    s->last_mode = mode;
    s->first = 0;
    s->dirty = (sk_rect){0};
    if (mode == SK_CLEAN) s->turns = 0;
    else if (mode == SK_PAGE && s->interval) ++s->turns;
    return SK_OK;
}

int sk_last_update(const sk_surface *s, sk_rect *area, int *mode)
{
    if (!s || !area || !mode) return SK_INVALID;
    if (!s->last_area.width) return SK_IDLE;
    *area = s->last_area;
    *mode = s->last_mode;
    return SK_OK;
}
