// SPDX-License-Identifier: GPL-3.0-only
/* Standalone demo: synthetic manga/image viewer with cache, prefetch and UI. */
#include "sk_device.h"
#include "sk_input.h"
#include "sk_mem.h"
#include "sk_panel.h"
#include "sk_prefetch.h"
#include "sk_raster.h"
#include "sk_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PAGE_W = 240, PAGE_H = 320, TOTAL_PAGES = 12 };

static void free_page(void *user, void *value, size_t bytes)
{
    (void)user;
    (void)bytes;
    free(value);
}

static uint8_t *render_synthetic_page(uint32_t page_num)
{
    size_t n = (size_t)PAGE_W * PAGE_H;
    uint8_t *buf = malloc(n);
    if (!buf) return NULL;
    memset(buf, 255, n);
    /* Top manga panel with halftone tone */
    for (uint32_t y = 12; y < 148; ++y) {
        for (uint32_t x = 12; x < 228; ++x) {
            unsigned v = 180u + ((y + page_num * 13u) % 60u);
            if (((x + y) % 5u) == 0u) v = 48u;
            buf[(size_t)y * PAGE_W + x] = (uint8_t)v;
        }
    }
    /* Panel border */
    for (uint32_t x = 12; x < 228; ++x) {
        buf[12 * PAGE_W + x] = buf[147 * PAGE_W + x] = 0;
        buf[13 * PAGE_W + x] = buf[146 * PAGE_W + x] = 0;
    }
    /* Bottom two panels */
    for (uint32_t y = 160; y < 308; ++y) {
        for (uint32_t x = 12; x < 114; ++x)
            buf[(size_t)y * PAGE_W + x] = (uint8_t)(((x ^ (y + page_num)) & 8u) ? 220 : 80);
        for (uint32_t x = 126; x < 228; ++x)
            buf[(size_t)y * PAGE_W + x] = (uint8_t)((y & 4u) ? 240 : 120);
    }
    return buf;
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "demo-viewer.pgm";
    const sk_device_profile *dev = sk_device_find("small");
    sk_surface *s = dev ? sk_create(dev->width, dev->height, dev->default_interval) : NULL;
    sk_panel *p = dev ? sk_panel_create(dev->width, dev->height, 0) : NULL;
    sk_input *inp = sk_input_create(NULL);
    sk_cache *cache = sk_cache_create((size_t)PAGE_W * PAGE_H * 4u, 6, free_page, NULL);
    sk_prefetch *pf = sk_prefetch_create(8);
    int ok = 0;
    if (!dev || !s || !p || !inp || !cache || !pf) goto done;

    sk_theme th = sk_theme_light();
    uint32_t current = 3;
    sk_prefetch_plan(pf, current, TOTAL_PAGES, 1);

    /* Simulate fulfilling prefetch queue into LRU cache */
    uint64_t jid = 0;
    uint32_t pg = 0;
    while (sk_prefetch_next(pf, &jid, &pg) == SK_OK) {
        if (sk_prefetch_is_cancelled(pf, jid)) continue;
        uint8_t *buf = render_synthetic_page(pg);
        if (!buf || sk_cache_put(cache, pg, buf, (size_t)PAGE_W * PAGE_H) != SK_OK) {
            free(buf);
            goto done;
        }
    }

    uint8_t *cur_buf = sk_cache_get(cache, current, NULL);
    if (!cur_buf) {
        cur_buf = render_synthetic_page(current);
        if (!cur_buf || sk_cache_put(cache, current, cur_buf, (size_t)PAGE_W * PAGE_H) != SK_OK) {
            free(cur_buf);
            goto done;
        }
    }

    sk_rect screen = {0, 0, dev->width, dev->height};
    sk_rect header, rest, footer, body;
    sk_rect_split_top(screen, 48, &header, &rest);
    sk_rect_split_bottom(rest, 52, &body, &footer);

    sk_ui_frame(s, &th, header, th.accent_bg, 0);
    sk_ui_label(s, &th, sk_rect_inset(header, 10), "SAKURA VIEWER - PAGE 4/12", SK_ALIGN_CENTER, th.accent_fg);
    sk_gray8 img = {cur_buf, (size_t)PAGE_W * PAGE_H, PAGE_W, PAGE_H, PAGE_W};
    sk_ui_image(s, &th, sk_rect_inset(body, 16), &img, 0, SK_BILINEAR | SK_DITHER16);
    sk_ui_frame(s, &th, footer, th.bg, 2);
    sk_progress(s, (sk_rect){20, footer.y + 18, footer.width - 40, 16}, 0, current + 1, TOTAL_PAGES, th.fg, th.muted);

    /* Simulate right-side tap gesture advancing page cleanly */
    sk_gesture g;
    if (sk_input_feed(inp, SK_INPUT_DOWN, 1, 500, 400, 10, &g) == SK_IDLE &&
        sk_input_feed(inp, SK_INPUT_UP, 1, 500, 400, 55, &g) == SK_OK &&
        g.type == SK_GESTURE_TAP) {
        sk_prefetch_plan(pf, current + 1, TOTAL_PAGES, 1);
    }

    ok = sk_panel_present(p, s, SK_PAGE) == SK_OK && sk_panel_save(p, out) == SK_OK;
done:
    sk_prefetch_destroy(pf);
    sk_cache_destroy(cache);
    sk_input_destroy(inp);
    sk_panel_destroy(p);
    sk_destroy(s);
    if (!ok) fputs("demo-viewer failed\n", stderr);
    return ok ? 0 : 1;
}
