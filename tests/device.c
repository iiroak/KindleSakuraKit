// SPDX-License-Identifier: GPL-3.0-only
#include "sk_device.h"

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

int main(void)
{
    size_t count = sk_device_count();
    assert(count == 5);
    assert(sk_device_at(count) == NULL);
    assert(sk_device_find(NULL) == NULL);
    assert(sk_device_find("") == NULL);
    assert(sk_device_find("unknown") == NULL);

    for (size_t i = 0; i < count; ++i) {
        const sk_device_profile *p = sk_device_at(i);
        assert(p != NULL);
        assert(p->id && *p->id);
        assert(p->name && *p->name);
        assert(p->width >= 16 && p->height >= 16);
        assert(p->width <= SK_MAX_SURFACE_BYTES / p->height);
        assert(p->dpi > 0);
        assert(p->ram_mib > 0);
        assert(p->default_interval == 6);
        assert(sk_device_find(p->id) == p);
        for (size_t j = i + 1; j < count; ++j)
            assert(strcmp(p->id, sk_device_at(j)->id) != 0);
    }

    const sk_device_profile *pw12 = sk_device_find("pw12");
    assert(pw12 && pw12->width == 1272 && pw12->height == 1696 && pw12->dpi == 300 &&
           pw12->ram_mib == 512);
    const sk_device_profile *small = sk_device_find("small");
    assert(small && small->width == 600 && small->height == 800 && small->ram_mib == 256);

    puts("device tests passed");
    return 0;
}
