// SPDX-License-Identifier: GPL-3.0-only
#include "sk_panel.h"
#undef NDEBUG
#include <assert.h>
#include <string.h>

int main(void)
{
    assert(!sk_panel_create(0, 1, 0) && !sk_panel_create(1, 0, 0));
    assert(!sk_panel_create(UINT32_MAX, UINT32_MAX, 0));
    assert(!sk_panel_create(1, 1, 101));
    sk_panel *p = sk_panel_create(3, 2, 20);
    sk_surface *s = sk_create(3, 2, 2);
    sk_surface *small = sk_create(1, 1, 0);
    int mode;
    sk_rect area;
    assert(p && s && small);
    assert(sk_panel_present(p, small, SK_UI) == SK_INVALID);
    assert(sk_panel_last(p, &area, &mode) == SK_IDLE);
    assert(sk_fill(s, 0, 0, 3, 2, 0) == SK_OK);
    assert(sk_panel_present(p, s, SK_PAGE) == SK_OK);
    assert(sk_panel_last(p, &area, &mode) == SK_OK && mode == SK_CLEAN);
    assert(sk_fill(s, 1, 1, 1, 1, 255) == SK_OK);
    assert(sk_panel_present(p, s, SK_PAGE) == SK_OK);
    assert(sk_panel_last(p, &area, &mode) == SK_OK && mode == SK_PAGE);
    assert(area.x == 1 && area.y == 1 && area.width == 1 && area.height == 1);
    assert(sk_panel_pixels(p)[4] == 204 && sk_pixels(s)[4] == 255);
    assert(sk_panel_present(p, s, SK_PAGE) == SK_IDLE);
    assert(sk_panel_set_ghosting(p, 101) == SK_INVALID);
    assert(sk_panel_set_ghosting(p, 0) == SK_OK);
    assert(sk_fill(s, 2, 1, 1, 1, 130) == SK_OK);
    assert(sk_panel_present(p, s, SK_UI) == SK_OK);
    assert(sk_panel_pixels(p)[4] == 204 && sk_panel_pixels(p)[5] == 130);
    assert(sk_fill(s, 0, 0, 1, 1, 77) == SK_OK);
    assert(sk_panel_present(p, s, SK_PAGE) == SK_OK);
    assert(sk_panel_last(p, &area, &mode) == SK_OK && mode == SK_CLEAN);
    assert(!memcmp(sk_panel_pixels(p), sk_pixels(s), 6));
    assert(sk_panel_save(p, "") == SK_INVALID);
    assert(sk_panel_save(p, "/dev/null/no-file") == SK_BACKEND);
    sk_destroy(s);
    sk_destroy(small);
    sk_panel_destroy(p);
    return 0;
}
