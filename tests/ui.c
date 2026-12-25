// SPDX-License-Identifier: GPL-3.0-only
#include "sk_ui.h"
#include "sk_panel.h"

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>

static int mock_text_calls;
static int mock_text(void *user, sk_surface *s, sk_rect r, const char *text, int align, uint8_t gray)
{
    (void)user; (void)align;
    ++mock_text_calls;
    if (!text || !*text) return SK_IDLE;
    return sk_fill_diff(s, (int32_t)r.x, (int32_t)r.y, 4, 4, gray);
}

int main(void)
{
    sk_theme light = sk_theme_light();
    sk_theme hc = sk_theme_high_contrast();
    sk_theme dark = sk_theme_dark();
    assert(light.bg == 255 && light.fg == 0);
    assert(hc.border_px == 3 && hc.scale_percent == 125);
    assert(dark.bg < dark.fg);

    sk_rect base = {10, 20, 200, 100};
    sk_rect in = sk_rect_inset(base, 5);
    assert(in.x == 15 && in.y == 25 && in.width == 190 && in.height == 90);
    assert(sk_rect_contains(base, 10, 20) && !sk_rect_contains(base, 210, 20));
    sk_rect a, b;
    sk_rect_split_top(base, 30, &a, &b);
    assert(a.height == 30 && b.y == 50 && b.height == 70);
    sk_rect_split_bottom(base, 25, &a, &b);
    assert(a.height == 75 && b.y == 95 && b.height == 25);
    sk_rect_split_left(base, 40, &a, &b);
    assert(a.width == 40 && b.x == 50 && b.width == 160);
    sk_rect_split_right(base, 60, &a, &b);
    assert(a.width == 140 && b.x == 150 && b.width == 60);

    sk_focus f;
    sk_focus_init(&f, 3);
    assert(sk_focus_next(&f) == 1);
    assert(sk_focus_next(&f) == 2);
    assert(sk_focus_next(&f) == 0);
    assert(sk_focus_prev(&f) == 2);
    assert(sk_focus_set(&f, 1) == SK_OK && f.index == 1);
    assert(sk_focus_set(&f, 3) == SK_INVALID);

    sk_surface *s = sk_create(600, 800, 6);
    sk_panel *p = sk_panel_create(600, 800, 0);
    assert(s && p);

    assert(sk_ui_button(s, &light, (sk_rect){20, 20, 160, 48}, "Open", SK_UI_FOCUSED) == SK_OK);
    assert(sk_ui_button(s, &dark, (sk_rect){200, 20, 160, 48}, "Save", SK_UI_PRESSED) == SK_OK);

    /* Slider draw + hit */
    sk_rect sl = {20, 90, 240, 32};
    assert(sk_ui_slider_draw(s, &light, sl, 50, 100, 1) == SK_OK);
    uint32_t sv = 0;
    assert(sk_ui_slider_hit(sl, 140, 106, 100, &sv) == SK_OK && sv == 50);
    assert(sk_ui_slider_hit(sl, 0, 0, 100, &sv) == SK_IDLE);

    /* Menu draw + hit */
    const char *items[] = {"Chapter 1", "Chapter 2", "Settings"};
    sk_grid menu = {{20, 140, 260, 150}, 1, 50, 3, 0};
    assert(sk_ui_menu_draw(s, &light, &menu, items, 1) == SK_OK);
    uint32_t mi = 0;
    assert(sk_ui_menu_hit(&menu, 40, 210, &mi) == SK_OK && mi == 1);

    /* Dialog draw + hit */
    sk_rect dlg = {40, 260, 520, 220};
    assert(sk_ui_dialog_draw(s, &hc, dlg, "Confirm", "Clear cache?", "OK", "Cancel", 1) == SK_OK);
    assert(sk_ui_dialog_hit(dlg, 1, 300, 265) == 0);
    /* Find primary and secondary button hits via scan inside dialog footer */
    int found1 = 0, found2 = 0;
    for (int32_t x = 100; x < 500; x += 20) {
        int h = sk_ui_dialog_hit(dlg, 1, x, 400);
        if (h == 1) found1 = 1;
        if (h == 2) found2 = 1;
    }
    assert(found1 && found2);

    /* Virtual keyboard draw + hit (alpha + symbols) */
    sk_rect kb = {20, 520, 560, 240};
    assert(sk_ui_keyboard_draw(s, &light, kb, 0, 0) == SK_OK);
    char ch = 0;
    int kidx = -1;
    assert(sk_ui_keyboard_hit(kb, 0, 48, 550, &ch, &kidx) == SK_OK && ch == 'Q' && kidx == 0);
    assert(sk_ui_keyboard_hit(kb, 1, 48, 550, &ch, &kidx) == SK_OK && ch == '1' && kidx == 0);
    assert(sk_ui_keyboard_hit(kb, 0, 300, 730, &ch, &kidx) == SK_OK && ch == ' ');

    /* Optional external text callback */
    sk_theme custom = light;
    custom.text_cb = mock_text;
    assert(sk_ui_label(s, &custom, (sk_rect){10, 10, 100, 20}, "Hi", SK_ALIGN_LEFT, 0) == SK_OK);
    assert(mock_text_calls == 1);

    assert(sk_panel_present(p, s, SK_PAGE) == SK_OK);
    sk_panel_destroy(p);
    sk_destroy(s);
    puts("ui tests passed");
    return 0;
}
