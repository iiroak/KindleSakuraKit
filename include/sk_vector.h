// SPDX-License-Identifier: GPL-3.0-only
#ifndef SK_VECTOR_H
#define SK_VECTOR_H

#include <stddef.h>
#include "sakurakit.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Resample a gray bitmap: area average when shrinking, bilinear when growing. */
int sk_scale_gray(const uint8_t *src, uint32_t sw, uint32_t sh, uint32_t sstride,
                  uint8_t *dst, uint32_t dw, uint32_t dh, uint32_t dstride);

/* Rasterise SVG text into two w*h planes (gray and coverage), keeping the
 * aspect ratio and centring the drawing. */
int sk_svg_render(const char *svg, size_t length, uint32_t w, uint32_t h,
                  uint8_t *gray, uint8_t *alpha);

#ifdef __cplusplus
}
#endif
#endif
