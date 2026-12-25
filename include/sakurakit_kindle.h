// SPDX-License-Identifier: GPL-3.0-only
#ifndef SAKURAKIT_KINDLE_H
#define SAKURAKIT_KINDLE_H
#include "sakurakit.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Experimental. Use with exclusive ownership of the PW12 screen, one
 * session per process, from one thread. Close before suspend or rotation.
 * The caller owns the surface and must destroy it separately. */
typedef struct sk_kindle sk_kindle;
sk_kindle *sk_kindle_open(void);
void sk_kindle_close(sk_kindle *device);
uint32_t sk_kindle_width(const sk_kindle *device);
uint32_t sk_kindle_height(const sk_kindle *device);
int sk_kindle_present(sk_kindle *device, sk_surface *surface, int intent);

#ifdef __cplusplus
}
#endif
#endif
