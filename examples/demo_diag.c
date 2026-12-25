// SPDX-License-Identifier: GPL-3.0-only
/* Standalone demo: diagnostics dashboard combining device, budget, cache, power, loop and UI. */
#include "sk_device.h"
#include "sk_loop.h"
#include "sk_mem.h"
#include "sk_panel.h"
#include "sk_power.h"
#include "sk_ui.h"

#include <stdio.h>

static int sample_task(void *user, uint64_t now_ms)
{
    (void)now_ms;
    int *ticks = user;
    ++(*ticks);
    return SK_OK;
}

int main(int argc, char **argv)
{
    const char *out = argc > 1 ? argv[1] : "demo-diag.pgm";
    const sk_device_profile *dev = sk_device_find("small");
    sk_surface *s = dev ? sk_create(dev->width, dev->height, dev->default_interval) : NULL;
    sk_panel *p = dev ? sk_panel_create(dev->width, dev->height, 0) : NULL;
    sk_budget *budget = sk_budget_create(32u * 1024u * 1024u);
    sk_cache *cache = sk_cache_create(8u * 1024u * 1024u, 32, NULL, NULL);
    sk_power *pwr = sk_power_create_sim(NULL);
    sk_loop *loop = sk_loop_create(8, 4);
    int ok = 0;
    if (!dev || !s || !p || !budget || !cache || !pwr || !loop) goto done;

    int task_runs = 0;
    sk_loop_task_add(loop, sample_task, &task_runs);
    sk_loop_step(loop, 100);
    sk_budget_reserve(budget, SK_MOD_SURFACE, (size_t)dev->width * dev->height);
    sk_budget_reserve(budget, SK_MOD_CACHE, 2u * 1024u * 1024u);
    sk_power_frontlight_set(pwr, (sk_frontlight){65, 35});

    sk_budget_stats bs;
    sk_battery_info bat;
    sk_frontlight fl;
    sk_power_battery(pwr, &bat);
    sk_power_frontlight_get(pwr, &fl);
    sk_budget_stats_total(budget, &bs);

    char line1[64], line2[64], line3[64];
    snprintf(line1, sizeof line1, "DEVICE: %s %ux%u", dev->id, dev->width, dev->height);
    snprintf(line2, sizeof line2, "RAM USED: %zu KIB / %zu MIB", bs.used / 1024u, bs.limit / (1024u * 1024u));
    snprintf(line3, sizeof line3, "BAT: %u%%  FL: %u%%  WARM: %u%%", bat.percent, fl.level, fl.warmth);

    sk_theme th = sk_theme_light();
    sk_rect screen = {0, 0, dev->width, dev->height};
    sk_rect header, body, kb_area;
    sk_rect_split_top(screen, 52, &header, &body);
    sk_rect_split_bottom(body, 280, &body, &kb_area);

    sk_ui_frame(s, &th, header, th.accent_bg, 0);
    sk_ui_label(s, &th, sk_rect_inset(header, 10), "DIAGNOSTICS CONSOLE", SK_ALIGN_CENTER, th.accent_fg);

    sk_ui_frame(s, &th, (sk_rect){20, 72, 560, 150}, th.bg, 2);
    sk_ui_label(s, &th, (sk_rect){36, 88, 528, 30}, line1, SK_ALIGN_LEFT, th.fg);
    sk_ui_label(s, &th, (sk_rect){36, 128, 528, 30}, line2, SK_ALIGN_LEFT, th.fg);
    sk_ui_label(s, &th, (sk_rect){36, 168, 528, 30}, line3, SK_ALIGN_LEFT, th.fg);

    sk_ui_label(s, &th, (sk_rect){20, 240, 240, 28}, "FRONTLIGHT", SK_ALIGN_LEFT, th.fg);
    sk_ui_slider_draw(s, &th, (sk_rect){20, 276, 560, 36}, fl.level, 100, 1);
    sk_ui_label(s, &th, (sk_rect){20, 328, 240, 28}, "WARMTH", SK_ALIGN_LEFT, th.fg);
    sk_ui_slider_draw(s, &th, (sk_rect){20, 364, 560, 36}, fl.warmth, 100, 0);

    sk_ui_button(s, &th, (sk_rect){20, 424, 176, 48}, "SUSPEND", 0);
    sk_ui_button(s, &th, (sk_rect){212, 424, 176, 48}, "CLEAN", SK_UI_CHECKED);
    sk_ui_button(s, &th, (sk_rect){404, 424, 176, 48}, "RECOVER", 0);

    sk_ui_keyboard_draw(s, &th, sk_rect_inset(kb_area, 16), 0, -1);

    ok = task_runs == 1 && sk_panel_present(p, s, SK_PAGE) == SK_OK && sk_panel_save(p, out) == SK_OK;
done:
    sk_loop_destroy(loop);
    sk_power_destroy(pwr);
    sk_cache_destroy(cache);
    sk_budget_destroy(budget);
    sk_panel_destroy(p);
    sk_destroy(s);
    if (!ok) fputs("demo-diag failed\n", stderr);
    return ok ? 0 : 1;
}
