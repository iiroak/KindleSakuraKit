// SPDX-License-Identifier: GPL-3.0-only
#ifndef SAKURAKIT_H
#define SAKURAKIT_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SK_ABI_VERSION 1u
#define SK_MAX_SURFACE_BYTES (16u * 1024u * 1024u)
typedef struct sk_surface sk_surface;
typedef struct sk_rect {
    uint32_t x, y, width, height;
} sk_rect;

/* Intent supplied by the app. Modes sent to the backend use the same values. */
enum { SK_UI = 0, SK_PAGE = 1, SK_CLEAN = 2 };
enum { SK_OK = 0, SK_IDLE = 1, SK_INVALID = -1, SK_BACKEND = -2, SK_BUSY = -3, SK_NOMEM = -4 };

/* One synchronous call per submitted frame. Pointers are borrowed until
 * return. Pixels start at (0,0), stride in bytes. Return 0 on success. */
typedef int (*sk_submit_fn)(void *user, const uint8_t *pixels, uint32_t stride,
                            const sk_rect *area, int mode);

uint32_t sk_abi_version(void);
/* White, one byte per pixel (0 black, 255 white). At most 16 MiB per surface.
 * The first frame always cleans. Interval N cleans again after N page turns,
 * 0 disables periodic cleaning. Single-threaded per surface. */
sk_surface *sk_create(uint32_t width, uint32_t height, uint32_t interval);
void sk_destroy(sk_surface *s);
uint32_t sk_width(const sk_surface *s);
uint32_t sk_height(const sk_surface *s);
/* Read-only, tightly packed, valid until destruction. */
const uint8_t *sk_pixels(const sk_surface *s);

/* Reuse an existing surface without reallocating. Resets pixels, dirty area,
 * page counter, first-frame flag and last update state. */
int sk_reset(sk_surface *s, uint8_t gray);

/* Destination is clipped. Nothing visible returns SK_IDLE. */
int sk_fill(sk_surface *s, int32_t x, int32_t y, uint32_t width, uint32_t height,
            uint8_t gray);
/* Like sk_fill, but only updates and dirties the minimal changed bounds.
 * Returns SK_IDLE if all clipped pixels already match gray. */
int sk_fill_diff(sk_surface *s, int32_t x, int32_t y, uint32_t width, uint32_t height,
                 uint8_t gray);
/* Source is gray8, with padding allowed. Supply the actual accessible byte
 * count. The source must not overlap the destination surface. */
int sk_blit(sk_surface *s, int32_t x, int32_t y, uint32_t width, uint32_t height,
            const uint8_t *src, size_t size, uint32_t stride);
/* Like sk_blit, but only updates and dirties the minimal changed bounds.
 * Returns SK_IDLE if all clipped pixels already match src. */
int sk_blit_diff(sk_surface *s, int32_t x, int32_t y, uint32_t width, uint32_t height,
                 const uint8_t *src, size_t size, uint32_t stride);

/* Union of pending draws, or full display for SK_CLEAN. No pending draws
 * returns SK_IDLE except explicit cleaning. Failure preserves dirty area and
 * page counter. Never destroy the surface from the callback. */
int sk_present(sk_surface *s, int intent, sk_submit_fn submit, void *user);
/* Last successfully submitted region and mode, before device-specific
 * alignment. Returns SK_IDLE if no frame has been accepted yet. */
int sk_last_update(const sk_surface *s, sk_rect *area, int *mode);

#ifdef __cplusplus
}
#endif
#endif
