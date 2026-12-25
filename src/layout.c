// SPDX-License-Identifier: GPL-3.0-only
#include "sk_layout.h"
#include <limits.h>

static int valid(sk_rect r)
{
    return r.width && r.height && r.width <= INT32_MAX && r.height <= INT32_MAX &&
           r.x <= INT32_MAX - r.width && r.y <= INT32_MAX - r.height;
}

static int offset(const sk_grid *g, uint64_t *scroll)
{
    if (!g || !valid(g->viewport) || !g->columns || g->columns > g->viewport.width ||
        !g->row_height) return SK_INVALID;
    uint64_t rows = ((uint64_t)g->count + g->columns - 1) / g->columns;
    uint64_t length = rows * g->row_height;
    uint64_t max = length > g->viewport.height ? length - g->viewport.height : 0;
    *scroll = g->scroll > max ? max : g->scroll;
    return SK_OK;
}

int sk_grid_range(const sk_grid *g, uint32_t *first, uint32_t *end)
{
    uint64_t scroll;
    if (!first || !end || offset(g, &scroll)) return SK_INVALID;
    uint64_t after = ((scroll + g->viewport.height - 1) / g->row_height + 1) * g->columns;
    *first = (uint32_t)(scroll / g->row_height * g->columns);
    *end = after < g->count ? (uint32_t)after : g->count;
    return SK_OK;
}

int sk_grid_cell(const sk_grid *g, uint32_t i, sk_rect *visible)
{
    uint64_t scroll;
    if (!visible || offset(g, &scroll) || i >= g->count) return SK_INVALID;
    uint64_t y = (uint64_t)(i / g->columns) * g->row_height;
    uint64_t bottom = y + g->row_height, limit = scroll + g->viewport.height;
    if (bottom <= scroll || y >= limit) return SK_IDLE;
    if (y < scroll) y = scroll;
    if (bottom > limit) bottom = limit;
    uint64_t col = i % g->columns;
    uint32_t left = (uint32_t)(col * g->viewport.width / g->columns);
    uint32_t right = (uint32_t)((col + 1) * g->viewport.width / g->columns);
    *visible = (sk_rect){g->viewport.x + left, g->viewport.y + (uint32_t)(y - scroll),
                         right - left, (uint32_t)(bottom - y)};
    return SK_OK;
}

int sk_grid_hit(const sk_grid *g, int32_t x, int32_t y, uint32_t *index)
{
    uint64_t scroll;
    if (!index || offset(g, &scroll)) return SK_INVALID;
    sk_rect r = g->viewport;
    if (x < 0 || y < 0 || (uint32_t)x - r.x >= r.width || (uint32_t)y - r.y >= r.height)
        return SK_IDLE;
    uint64_t row = (scroll + ((uint32_t)y - r.y)) / g->row_height;
    /* Inverse of floor(column * width / columns) at non-divisible widths. */
    uint64_t col = (((uint64_t)x - r.x + 1) * g->columns - 1) / r.width;
    uint64_t i = row * g->columns + col;
    if (i >= g->count) return SK_IDLE;
    *index = (uint32_t)i;
    return SK_OK;
}

int sk_progress(sk_surface *s, sk_rect r, uint32_t previous, uint32_t value,
                uint32_t total, uint8_t foreground, uint8_t background)
{
    if (!s || !valid(r) || !total || previous > total || value > total) return SK_INVALID;
    uint32_t a = (uint32_t)((uint64_t)r.width * previous / total);
    uint32_t b = (uint32_t)((uint64_t)r.width * value / total);
    if (a == b) return SK_IDLE;
    return sk_fill(s, (int32_t)(r.x + (a < b ? a : b)), (int32_t)r.y,
                   a < b ? b - a : a - b, r.height, a < b ? foreground : background);
}
