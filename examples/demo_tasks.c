// SPDX-License-Identifier: GPL-3.0-only
/* Standalone demo: E-Ink task list with virtual grid, progress bar and dialog. */
#include "sk_device.h"
#include "sk_input.h"
#include "sk_layout.h"
#include "sk_panel.h"
#include "sk_ui.h"

#include <stdio.h>

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "demo-tasks.pgm";
    const sk_device_profile *dev = sk_device_find("small");
    sk_surface *s = dev ? sk_create(dev->width, dev->height, dev->default_interval) : NULL;
    sk_panel *p = dev ? sk_panel_create(dev->width, dev->height, 0) : NULL;
    sk_input *inp = sk_input_create(NULL);
    int ok = 0;
    if (!dev || !s || !p || !inp) goto done;

    static const char *const tasks[] = {
        "[X] CORE C11 SURFACE",
        "[X] INPUT GESTURES",
        "[X] RASTER TRANSFORM",
        "[X] LRU MEMORY CACHE",
        "[ ] PW12 HARDWARE TEST",
        "[ ] SAKURAREADER BACKEND",
    };
    const uint32_t count = (uint32_t)(sizeof(tasks) / sizeof(tasks[0]));
    const uint32_t done_count = 4;

    sk_theme th = sk_theme_light();
    sk_rect screen = {0, 0, dev->width, dev->height};
    sk_rect header, rest, prog_area, body;
    sk_rect_split_top(screen, 52, &header, &rest);
    sk_rect_split_top(rest, 40, &prog_area, &body);

    sk_ui_frame(s, &th, header, th.accent_bg, 0);
    sk_ui_label(s, &th, sk_rect_inset(header, 10), "E-INK TASKS (4/6)", SK_ALIGN_CENTER, th.accent_fg);
    sk_fill(s, 20, (int32_t)prog_area.y + 12, prog_area.width - 40, 16, th.muted);
    sk_progress(s, (sk_rect){20, prog_area.y + 12, prog_area.width - 40, 16},
                0, done_count, count, th.fg, th.muted);

    sk_grid list = {sk_rect_inset(body, 20), 1, 64, count, 0};
    sk_ui_menu_draw(s, &th, &list, tasks, 4);

    /* Confirm button + simulated dialog overlay */
    sk_ui_button(s, &th, (sk_rect){20, body.y + 420, 260, 48}, "SYNC", SK_UI_FOCUSED);
    sk_ui_button(s, &th, (sk_rect){320, body.y + 420, 260, 48}, "CLEAR", 0);
    sk_ui_dialog_draw(s, &th, (sk_rect){40, 360, 520, 280},
                      "MARK COMPLETE?", "HW TEST PENDING", "OK", "CANCEL", 1);

    /* Verify menu hit testing */
    uint32_t hit = 0;
    if (sk_ui_menu_hit(&list, 100, (int32_t)(list.viewport.y + 10), &hit) != SK_OK || hit != 0)
        goto done;

    ok = sk_panel_present(p, s, SK_PAGE) == SK_OK && sk_panel_save(p, out) == SK_OK;
done:
    sk_input_destroy(inp);
    sk_panel_destroy(p);
    sk_destroy(s);
    if (!ok) fputs("demo-tasks failed\n", stderr);
    return ok ? 0 : 1;
}
