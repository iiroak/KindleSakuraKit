// SPDX-License-Identifier: GPL-3.0-only
#include "sk_panel.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct sk_panel {
    uint32_t width, height, ghost;
    sk_rect area;
    int mode;
    uint8_t pixels[];
};

sk_panel *sk_panel_create(uint32_t width, uint32_t height, uint32_t ghost_percent)
{
    if (!width || !height || width > SK_MAX_SURFACE_BYTES / height || ghost_percent > 100)
        return NULL;
    size_t size = (size_t)width * height;
    sk_panel *p = malloc(sizeof(*p) + size);
    if (!p) return NULL;
    *p = (sk_panel){.width = width, .height = height, .ghost = ghost_percent};
    memset(p->pixels, 255, size);
    return p;
}

void sk_panel_destroy(sk_panel *p) { free(p); }
const uint8_t *sk_panel_pixels(const sk_panel *p) { return p ? p->pixels : NULL; }

int sk_panel_set_ghosting(sk_panel *p, uint32_t percent)
{
    if (!p || percent > 100) return SK_INVALID;
    p->ghost = percent;
    return SK_OK;
}

static int update(void *user, const uint8_t *pixels, uint32_t stride, const sk_rect *r, int mode)
{
    sk_panel *p = user;
    uint32_t ghost = mode == SK_CLEAN ? 0 : p->ghost;
    for (uint32_t row = r->y; row < r->y + r->height; ++row) {
        uint8_t *dst = p->pixels + row * p->width + r->x;
        const uint8_t *src = pixels + row * stride + r->x;
        if (!ghost) {
            memcpy(dst, src, r->width);
        } else {
            for (uint32_t i = 0; i < r->width; ++i)
                dst[i] = (uint8_t)((dst[i] * ghost + src[i] * (100 - ghost) + 50) / 100);
        }
    }
    p->area = *r;
    p->mode = mode;
    return 0;
}

int sk_panel_present(sk_panel *p, sk_surface *s, int intent)
{
    if (!p || sk_width(s) != p->width || sk_height(s) != p->height) return SK_INVALID;
    return sk_present(s, intent, update, p);
}

int sk_panel_last(const sk_panel *p, sk_rect *area, int *mode)
{
    if (!p || !area || !mode) return SK_INVALID;
    if (!p->area.width) return SK_IDLE;
    *area = p->area;
    *mode = p->mode;
    return SK_OK;
}

int sk_panel_save(const sk_panel *p, const char *path)
{
    if (!p || !path || !*path) return SK_INVALID;
    FILE *f = fopen(path, "wb");
    if (!f) return SK_BACKEND;
    size_t n = (size_t)p->width * p->height;
    int ok = fprintf(f, "P5\n%u %u\n255\n", p->width, p->height) > 0 &&
             fwrite(p->pixels, 1, n, f) == n;
    return fclose(f) == 0 && ok ? SK_OK : SK_BACKEND;
}
