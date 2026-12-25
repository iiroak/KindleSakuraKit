// SPDX-License-Identifier: GPL-3.0-only
#ifndef SK_RASTER_H
#define SK_RASTER_H
#include "sakurakit.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Borrowed grayscale pixels, 0 black to 255 white. size counts readable bytes,
 * stride counts bytes per row. No padding is required after the last row. */
typedef struct sk_gray8 {
    const uint8_t *pixels;
    size_t size;
    uint32_t width, height, stride;
} sk_gray8;

enum { SK_NEAREST = 0, SK_BILINEAR = 1, SK_DITHER16 = 2 };

/* Center the rotated crop inside width x height, preserving aspect ratio.
 * A NULL crop means the whole image. Angles are clockwise: 0, 90, 180, 270.
 * Returns SK_OK or SK_INVALID. On failure out is unchanged. */
int sk_raster_fit(const sk_gray8 *image, const sk_rect *crop, int degrees,
                  uint32_t width, uint32_t height, sk_rect *out);

/* Crop in source coordinates, rotate, scale to x,y,width,height and clip to s.
 * Samples at pixel centers. Flags: SK_NEAREST or SK_BILINEAR, optionally OR
 * SK_DITHER16. The input must not overlap s. No heap allocation or presentation.
 * Returns SK_OK, SK_IDLE (invisible), SK_BUSY or SK_INVALID. */
int sk_raster_draw(sk_surface *s, const sk_gray8 *image, const sk_rect *crop,
                   int32_t x, int32_t y, uint32_t width, uint32_t height,
                   int degrees, unsigned flags);

#ifdef __cplusplus
}
#endif
#endif
