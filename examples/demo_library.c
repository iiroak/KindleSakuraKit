// SPDX-License-Identifier: GPL-3.0-only
/* Standalone demo: 3-column manga library grid with covers and progress bars. */
#include "sk_device.h"
#include "sk_layout.h"
#include "sk_panel.h"
#include "sk_ui.h"

#include <stdio.h>

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "demo-library.pgm";
    const sk_device_profile *dev = sk_device_find("small");
    sk_surface *s = dev ? sk_create(dev->width, dev->height, dev->default_interval) : NULL;
    sk_panel *p = dev ? sk_panel_create(dev->width, dev->height, 0) : NULL;
    int ok = 0;
    if (!dev || !s || !p) goto done;

    static const char *const titles[] = {
        "VOL 01", "VOL 02", "VOL 03",
        "VOL 04", "VOL 05", "VOL 06",
        "VOL 07", "VOL 08", "VOL 09"
    };
    static const uint32_t pct[] = {100, 100, 82, 45, 12, 0, 0, 0, 0};

    sk_theme th = sk_theme_light();
    sk_rect screen = {0, 0, dev->width, dev->height};
    sk_rect header, body, footer;
    sk_rect_split_top(screen, 52, &header, &body);
    sk_rect_split_bottom(body, 48, &body, &footer);

    sk_ui_frame(s, &th, header, th.accent_bg, 0);
    sk_ui_label(s, &th, sk_rect_inset(header, 10), "SAKURA LIBRARY", SK_ALIGN_CENTER, th.accent_fg);

    sk_grid grid = {sk_rect_inset(body, 16), 3, 210, 9, 0};
    uint32_t first = 0, end = 0;
    if (sk_grid_range(&grid, &first, &end) != SK_OK) goto done;

    for (uint32_t i = first; i < end; ++i) {
        sk_rect cell;
        if (sk_grid_cell(&grid, i, &cell) != SK_OK) continue;
        sk_rect card = sk_rect_inset(cell, 8);
        sk_ui_frame(s, &th, card, th.bg, i == 2 ? 4 : 2);
        sk_rect cover, meta, bar;
        sk_rect_split_bottom(sk_rect_inset(card, 6), 44, &cover, &meta);
        sk_fill(s, (int32_t)cover.x, (int32_t)cover.y, cover.width, cover.height,
                (uint8_t)(40 + (i * 22) % 180));
        sk_ui_label(s, &th, cover, titles[i], SK_ALIGN_CENTER, 255);
        sk_rect_split_bottom(meta, 12, &meta, &bar);
        sk_ui_label(s, &th, meta, titles[i], SK_ALIGN_LEFT, th.fg);
        sk_fill(s, (int32_t)bar.x, (int32_t)bar.y, bar.width, bar.height, th.muted);
        sk_progress(s, bar, 0, pct[i], 100, th.fg, th.muted);
    }

    sk_ui_frame(s, &th, footer, th.bg, 2);
    sk_ui_label(s, &th, sk_rect_inset(footer, 8), "FILTER: ALL  |  SORT: RECENT", SK_ALIGN_CENTER, th.fg);

    ok = sk_panel_present(p, s, SK_PAGE) == SK_OK && sk_panel_save(p, out) == SK_OK;
done:
    sk_panel_destroy(p);
    sk_destroy(s);
    if (!ok) fputs("demo-library failed\n", stderr);
    return ok ? 0 : 1;
}
