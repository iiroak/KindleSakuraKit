// SPDX-License-Identifier: GPL-3.0-only
#include "sk_device.h"

#include <string.h>

static const sk_device_profile profiles[] = {
    {"pw12", "Kindle Paperwhite 12", 1272, 1696, 300, 512, 6},
    {"pw11", "Kindle Paperwhite 11", 1236, 1648, 300, 512, 6},
    {"basic11", "Kindle 11", 1072, 1448, 300, 512, 6},
    {"scribe", "Kindle Scribe", 1860, 2480, 300, 1024, 6},
    {"small", "Compact 600x800", 600, 800, 167, 256, 6},
};

size_t sk_device_count(void)
{
    return sizeof(profiles) / sizeof(profiles[0]);
}

const sk_device_profile *sk_device_at(size_t index)
{
    if (index >= sk_device_count()) return NULL;
    return &profiles[index];
}

const sk_device_profile *sk_device_find(const char *id)
{
    if (!id || !*id) return NULL;
    for (size_t i = 0; i < sk_device_count(); ++i) {
        if (!strcmp(profiles[i].id, id)) return &profiles[i];
    }
    return NULL;
}
