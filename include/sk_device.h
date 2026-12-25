// SPDX-License-Identifier: GPL-3.0-only
#ifndef SK_DEVICE_H
#define SK_DEVICE_H

#include "sakurakit.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Static target device description for layout, emulation and benchmarks. */
typedef struct sk_device_profile {
    const char *id;
    const char *name;
    uint32_t width;
    uint32_t height;
    uint32_t dpi;
    uint32_t ram_mib;
    uint32_t default_interval;
} sk_device_profile;

size_t sk_device_count(void);
const sk_device_profile *sk_device_at(size_t index);
const sk_device_profile *sk_device_find(const char *id);

#ifdef __cplusplus
}
#endif
#endif
