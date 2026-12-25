// SPDX-License-Identifier: GPL-3.0-only
#ifndef SK_LAYOUT_H
#define SK_LAYOUT_H
#include "sakurakit.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Fixed-height virtual grid. One column is a list. Offset in pixels,
 * automatically clamped. No object or storage per item. */
typedef struct sk_grid {
    sk_rect viewport;
    uint32_t columns, row_height, count;
    uint64_t scroll;
} sk_grid;

/* Half-open range [first, end), including partial rows. */
int sk_grid_range(const sk_grid *grid, uint32_t *first, uint32_t *end);
int sk_grid_cell(const sk_grid *grid, uint32_t index, sk_rect *visible);
int sk_grid_hit(const sk_grid *grid, int32_t x, int32_t y, uint32_t *index);
/* Repaint only the span between two positions. Initialize the track in the
 * background color before the first call. Values in [0, total]. */
int sk_progress(sk_surface *s, sk_rect track, uint32_t previous, uint32_t value,
                uint32_t total, uint8_t foreground, uint8_t background);

#ifdef __cplusplus
}
#endif
#endif
