// SPDX-License-Identifier: GPL-3.0-only
#include "sakurakit.h"
#undef NDEBUG
#include <assert.h>
#include <string.h>

typedef struct {
    sk_surface *s;
    int fail, calls, mode;
    sk_rect area;
} record;

static int capture(void *user, const uint8_t *pixels, uint32_t stride, const sk_rect *area, int mode)
{
    record *r = user;
    assert(pixels == sk_pixels(r->s) && stride == sk_width(r->s));
    assert(sk_fill(r->s, 0, 0, 1, 1, 0) == SK_BUSY);
    assert(sk_present(r->s, SK_UI, capture, r) == SK_BUSY);
    r->calls++;
    r->area = *area;
    r->mode = mode;
    return r->fail;
}

static void cadence(uint32_t interval)
{
    sk_surface *s = sk_create(8, 4, interval);
    record r = {.s = s};
    assert(s);
    for (unsigned i = 0; i < 25; i++) {
        assert(sk_fill(s, 0, 0, 1, 1, (uint8_t)i) == SK_OK);
        assert(sk_present(s, SK_PAGE, capture, &r) == SK_OK);
        int clean = !i || (interval && i % interval == 0);
        assert(r.mode == (clean ? SK_CLEAN : SK_PAGE));
        assert(r.area.width == (clean ? 8u : 1u));
        assert(sk_fill(s, 2, 2, 1, 1, 7) == SK_OK);
        assert(sk_present(s, SK_UI, capture, &r) == SK_OK && r.mode == SK_UI);
    }
    assert(r.calls == 50);
    assert(sk_present(s, SK_CLEAN, capture, &r) == SK_OK && r.area.height == 4);
    sk_destroy(s);
}

int main(void)
{
    assert(sk_abi_version() == SK_ABI_VERSION);
    assert(!sk_create(0, 1, 1) && !sk_create(1, 0, 1));
    assert(!sk_create(UINT32_MAX, UINT32_MAX, 1) && !sk_create(4096, 4097, 0));
    assert(sk_fill(NULL, 0, 0, 1, 1, 0) == SK_INVALID);
    sk_destroy(NULL);
    sk_surface *s = sk_create(4, 3, 2);
    assert(s && sk_width(s) == 4 && sk_height(s) == 3);
    record r = {.s = s, .fail = 1};
    assert(sk_present(s, 7, capture, &r) == SK_INVALID);
    assert(sk_present(s, SK_UI, NULL, NULL) == SK_INVALID);
    assert(sk_present(s, SK_PAGE, capture, &r) == SK_BACKEND);
    sk_rect area;
    int mode;
    assert(sk_last_update(s, &area, &mode) == SK_IDLE);
    r.fail = 0;
    assert(sk_present(s, SK_PAGE, capture, &r) == SK_OK && r.mode == SK_CLEAN);
    assert(sk_last_update(s, &area, &mode) == SK_OK && mode == SK_CLEAN);
    assert(area.width == 4 && area.height == 3);
    assert(sk_fill(s, INT32_MAX, 0, UINT32_MAX, 1, 42) == SK_IDLE);
    assert(sk_fill(s, INT32_MIN, 0, 1, 1, 42) == SK_IDLE);
    assert(sk_fill(s, 0, 0, 0, 1, 42) == SK_IDLE);
    assert(sk_blit(s, 0, 0, 1, 1, NULL, 1, 1) == SK_INVALID);
    const uint8_t source[] = {1,2,3,0,4,5,6,0,7,8,9};
    assert(sk_blit(s, 0, 0, 3, 3, source, sizeof source, 2) == SK_INVALID);
    assert(sk_blit(s, 0, 0, 3, 3, source, sizeof source - 1, 4) == SK_INVALID);
    assert(sk_blit(s, 0, 0, 3, UINT32_MAX, source, sizeof source, UINT32_MAX) == SK_INVALID);
    assert(sk_present(s, SK_PAGE, capture, &r) == SK_IDLE && r.calls == 2);
    assert(sk_blit(s, -1, -1, 3, 3, source, sizeof source, 4) == SK_OK);
    assert(sk_fill(s, 2, 1, 1, UINT32_MAX, 33) == SK_OK);
    const uint8_t expected[] = {5,6,255,255,8,9,33,255,255,255,33,255};
    assert(!memcmp(sk_pixels(s), expected, sizeof expected));
    r.fail = 1;
    assert(sk_present(s, SK_PAGE, capture, &r) == SK_BACKEND);
    r.fail = 0;
    assert(sk_present(s, SK_PAGE, capture, &r) == SK_OK && r.mode == SK_PAGE);
    assert(sk_last_update(s, &area, &mode) == SK_OK && mode == SK_PAGE);
    assert(area.width == 3 && area.height == 3);
    assert(!r.area.x && !r.area.y && r.area.width == 3 && r.area.height == 3);
    assert(sk_fill(s, INT32_MIN, 0, UINT32_MAX, 1, 42) == SK_OK);
    assert(sk_present(s, SK_PAGE, capture, &r) == SK_OK && r.mode == SK_CLEAN);
    sk_destroy(s);

    cadence(0);
    cadence(1);
    cadence(6);
    cadence(UINT32_MAX);

    /* Test sk_reset, sk_fill_diff and sk_blit_diff */
    assert(sk_reset(NULL, 128) == SK_INVALID);
    sk_surface *d = sk_create(8, 6, 4);
    assert(d);
    record dr = {.s = d};
    assert(sk_fill_diff(d, 0, 0, 8, 6, 255) == SK_IDLE);
    assert(sk_present(d, SK_PAGE, capture, &dr) == SK_OK && dr.mode == SK_CLEAN);
    assert(sk_fill_diff(d, 0, 0, 8, 6, 255) == SK_IDLE);
    assert(sk_present(d, SK_UI, capture, &dr) == SK_IDLE);
    assert(sk_fill_diff(d, 2, 1, 4, 3, 255) == SK_IDLE);
    assert(sk_fill(d, 3, 2, 2, 1, 100) == SK_OK);
    assert(sk_present(d, SK_UI, capture, &dr) == SK_OK);
    /* Only (3,2)-(4,2) should be dirtied by a full-area diff fill back to 255 */
    assert(sk_fill_diff(d, 0, 0, 8, 6, 255) == SK_OK);
    assert(sk_present(d, SK_UI, capture, &dr) == SK_OK);
    assert(dr.area.x == 3 && dr.area.y == 2 && dr.area.width == 2 && dr.area.height == 1);

    uint8_t img[4 * 3];
    memset(img, 255, sizeof img);
    assert(sk_blit_diff(d, 1, 1, 4, 3, img, sizeof img, 4) == SK_IDLE);
    assert(sk_present(d, SK_UI, capture, &dr) == SK_IDLE);
    img[1 * 4 + 2] = 42;
    img[2 * 4 + 3] = 77;
    assert(sk_blit_diff(d, 1, 1, 4, 3, img, sizeof img, 4) == SK_OK);
    assert(sk_present(d, SK_UI, capture, &dr) == SK_OK);
    assert(dr.area.x == 3 && dr.area.y == 2 && dr.area.width == 2 && dr.area.height == 2);
    assert(sk_blit_diff(d, 1, 1, 4, 3, img, sizeof img, 4) == SK_IDLE);
    assert(sk_blit_diff(d, 0, 0, 4, 3, NULL, 12, 4) == SK_INVALID);

    assert(sk_reset(d, 17) == SK_OK);
    assert(sk_last_update(d, &area, &mode) == SK_IDLE);
    assert(sk_pixels(d)[0] == 17 && sk_pixels(d)[8 * 6 - 1] == 17);
    assert(sk_present(d, SK_PAGE, capture, &dr) == SK_OK && dr.mode == SK_CLEAN);
    assert(dr.area.x == 0 && dr.area.y == 0 && dr.area.width == 8 && dr.area.height == 6);
    sk_destroy(d);
    return 0;
}
