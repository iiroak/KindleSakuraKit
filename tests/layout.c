// SPDX-License-Identifier: GPL-3.0-only
#include "sk_layout.h"
#include "sk_panel.h"
#undef NDEBUG
#include <assert.h>

int main(void)
{
    sk_grid g = {{5, 7, 17, 13}, 3, 5, 1000000, 3};
    uint32_t first, end, index;
    sk_rect r;
    assert(sk_grid_range(&g, &first, &end) == SK_OK && first == 0 && end == 12);
    assert(sk_grid_cell(&g, 0, &r) == SK_OK && r.y == 7 && r.height == 2);
    assert(sk_grid_cell(&g, 12, &r) == SK_IDLE);
    assert(sk_grid_hit(&g, 4, 7, &index) == SK_IDLE);
    assert(sk_grid_hit(&g, 5, 20, &index) == SK_IDLE);
    for (unsigned i = 0; i < 40; ++i) {
        g.scroll = i;
        assert(sk_grid_range(&g, &first, &end) == SK_OK);
        for (int y = 7; y < 20; ++y) {
            for (int x = 5; x < 22; ++x) {
                assert(sk_grid_hit(&g, x, y, &index) == SK_OK);
                assert(index >= first && index < end);
                assert(sk_grid_cell(&g, index, &r) == SK_OK);
                assert((unsigned)x - r.x < r.width && (unsigned)y - r.y < r.height);
            }
        }
    }
    g.scroll = UINT64_MAX;
    assert(sk_grid_hit(&g, 5, 19, &index) == SK_OK && index == 999999);
    assert(sk_grid_hit(&g, 16, 19, &index) == SK_IDLE);
    g.columns = 1;
    g.count = g.row_height = UINT32_MAX;
    assert(sk_grid_range(&g, &first, &end) == SK_OK && end == UINT32_MAX && first == end - 1);
    assert(sk_grid_cell(&g, first, &r) == SK_OK && r.height == 13);
    g.count = 0;
    assert(sk_grid_range(&g, &first, &end) == SK_OK && !first && !end);
    assert(sk_grid_hit(&g, 12, 13, &index) == SK_IDLE);
    g.columns = 18;
    assert(sk_grid_range(&g, &first, &end) == SK_INVALID);
    sk_surface *s = sk_create(20, 10, 6);
    sk_panel *p = sk_panel_create(20, 10, 0);
    sk_rect track = {1, 8, 18, 2};
    int mode;
    assert(sk_panel_present(p, s, SK_UI) == SK_OK);
    assert(sk_progress(s, track, 0, 1, 3, 0, 255) == SK_OK);
    assert(sk_panel_present(p, s, SK_UI) == SK_OK);
    assert(sk_panel_last(p, &r, &mode) == SK_OK && r.x == 1 && r.width == 6 && r.height == 2);
    assert(sk_progress(s, track, 1, 0, 3, 0, 255) == SK_OK);
    assert(sk_pixels(s)[161] == 255);
    assert(sk_progress(s, track, 0, 1, 100, 0, 255) == SK_IDLE);
    assert(sk_progress(s, track, 0, 1, 0, 0, 255) == SK_INVALID);
    sk_panel_destroy(p);
    sk_destroy(s);
    return 0;
}
