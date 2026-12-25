// SPDX-License-Identifier: GPL-3.0-only
#ifndef SK_IMAGE_H
#define SK_IMAGE_H
#include "sk_raster.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Optional decoder for still JPEG, PNG and WebP. Input memory is borrowed
 * only during the call. Returns NULL on unsupported, oversized or corrupt data.
 * The viewport is a hint for native downsampling. Use sk_raster_fit afterwards.
 * Budget bounds the allocated output (including WebP scratch), not codec state. */
typedef struct sk_image sk_image;
sk_image *sk_image_decode(const uint8_t *data, size_t size, uint32_t view_width,
                          uint32_t view_height, size_t budget);
const sk_gray8 *sk_image_view(const sk_image *image);
void sk_image_destroy(sk_image *image);
#ifdef __cplusplus
}
#endif
#endif
