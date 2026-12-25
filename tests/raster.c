// SPDX-License-Identifier: GPL-3.0-only
#include "sk_raster.h"

#undef NDEBUG
#include <assert.h>
#include <string.h>

/* The final row has no trailing padding. */
static const uint8_t data[] = {90,91,92,93,99, 80,1,2,3,99, 70,4,5,6};
static const sk_gray8 source = {data, sizeof data, 4, 3, 5};
static const sk_rect crop = {1, 1, 3, 2};

static int submit(void *ctx, const uint8_t *pixels, uint32_t stride, const sk_rect *rect, int mode)
{
    (void)pixels;
    (void)stride;
    (void)mode;
    sk_surface *s = ctx;
    assert(sk_raster_draw(s, &source, NULL, 0, 0, 2, 2, 90, SK_NEAREST) == SK_BUSY);
    assert(rect->width && rect->height);
    return 0;
}

static void rotations(void)
{
    const uint8_t expected[][6] = {
        {1,2,3,4,5,6}, {4,1,5,2,6,3}, {6,5,4,3,2,1}, {3,6,2,5,1,4}
    };
    for (int angle = 0; angle < 360; angle += 90) {
        uint32_t w = angle % 180 ? 2 : 3;
        sk_surface *s = sk_create(w, 6 / w, 6);
        assert(s);
        for (unsigned filter = SK_NEAREST; filter <= SK_BILINEAR; ++filter) {
            assert(sk_raster_draw(s, &source, &crop, 0, 0, w, 6 / w, angle, filter) == SK_OK);
            assert(!memcmp(sk_pixels(s), expected[angle / 90], 6));
        }
        sk_destroy(s);
    }
}

static void fit(void)
{
    sk_rect area = {0};
    assert(sk_raster_fit(&source, NULL, 0, 1272, 1696, &area) == SK_OK);
    assert(!area.x && area.y == 371 && area.width == 1272 && area.height == 954);
    assert(sk_raster_fit(&source, NULL, 90, 1272, 1696, &area) == SK_OK);
    assert(!area.x && !area.y && area.width == 1272 && area.height == 1696);
    assert(sk_raster_fit(&source, &crop, 180, 10, 16, &area) == SK_OK);
    assert(!area.x && area.y == 4 && area.width == 10 && area.height == 7);
    assert(sk_raster_fit(&source, NULL, 270, 1, 1, &area) == SK_OK);
    assert(area.width == 1 && area.height == 1);
    sk_rect thin = {1, 0, 1, 3};
    assert(sk_raster_fit(&source, &thin, 0, 10, 1, &area) == SK_OK);
    assert(area.width == 1 && area.height == 1 && area.x == 4 && !area.y);
    assert(sk_raster_fit(&source, &crop, 270, UINT32_MAX, UINT32_MAX, &area) == SK_OK);
    assert(area.width == 2863311530u && area.height == UINT32_MAX);
    assert(sk_raster_fit(&source, NULL, 0, 0, 100, &area) == SK_INVALID);
    assert(sk_raster_fit(&source, NULL, 45, 1, 1, &area) == SK_INVALID);
    assert(sk_raster_fit(&source, NULL, 0, 1, 1, NULL) == SK_INVALID);
    assert(sk_raster_fit(NULL, NULL, 0, 1, 1, &area) == SK_INVALID);
    assert(area.width == 2863311530u && area.height == UINT32_MAX);
}

static void sampling(void)
{
    sk_surface *s = sk_create(4, 4, 6);
    assert(s);
    const uint8_t src[] = {0, 64, 128, 192};
    const sk_gray8 img = {src, sizeof src, 2, 2, 2};
    const uint8_t nearest[] = {0,0,64,64, 0,0,64,64, 128,128,192,192, 128,128,192,192};
    const uint8_t linear[] = {0,16,48,64, 32,48,80,96, 96,112,144,160, 128,144,176,192};
    assert(sk_raster_draw(s, &img, NULL, 0, 0, 4, 4, 0, SK_NEAREST) == SK_OK);
    assert(!memcmp(sk_pixels(s), nearest, sizeof nearest));
    assert(sk_raster_draw(s, &img, NULL, 0, 0, 4, 4, 0, SK_BILINEAR) == SK_OK);
    assert(!memcmp(sk_pixels(s), linear, sizeof linear));
    assert(sk_raster_draw(s, &img, NULL, 0, 0, 1, 1, 0, SK_BILINEAR) == SK_OK);
    assert(sk_pixels(s)[0] == 96);
    assert(sk_raster_draw(s, &img, NULL, 0, 0, 1, 1, 0, SK_NEAREST) == SK_OK);
    assert(sk_pixels(s)[0] == 192);
    assert(sk_present(s, SK_PAGE, submit, s) == SK_OK);
    assert(sk_raster_draw(s, &source, &crop, -1, 2, 3, 2, 0, SK_NEAREST) == SK_OK);
    assert(sk_pixels(s)[8] == 2 && sk_pixels(s)[9] == 3);
    assert(sk_pixels(s)[12] == 5 && sk_pixels(s)[13] == 6);
    assert(sk_present(s, SK_UI, submit, s) == SK_OK);
    sk_rect rect;
    int mode;
    assert(sk_last_update(s, &rect, &mode) == SK_OK && mode == SK_UI);
    assert(!rect.x && rect.y == 2 && rect.width == 2 && rect.height == 2);
    assert(sk_raster_draw(s, &img, NULL, INT32_MIN, INT32_MIN, UINT32_MAX, UINT32_MAX,
                          90, SK_BILINEAR) == SK_OK);
    for (int i = 0; i < 16; ++i) assert(sk_pixels(s)[i] == 96);
    sk_destroy(s);
}

static void dithering(void)
{
    uint8_t v = 0;
    sk_gray8 img = {&v, 1, 1, 1, 1};
    sk_surface *s = sk_create(4, 4, 0);
    assert(s);
    for (int gray = 0; gray <= 255; ++gray) {
        v = (uint8_t)gray;
        assert(sk_raster_draw(s, &img, NULL, 0, 0, 4, 4, 270, SK_DITHER16 | SK_BILINEAR) == SK_OK);
        int sum = 0;
        for (int i = 0; i < 16; ++i) {
            int result = sk_pixels(s)[i];
            assert(result % 17 == 0 && result > gray - 17 && result < gray + 17);
            sum += result;
        }
        assert(sum >= gray * 16 - 8 && sum <= gray * 16 + 8);
    }
    sk_destroy(s);
}

/* A clipped render must match the same pixels in the full render, including
 * interpolation at both edges and the horizontal block boundary. */
static void clipping(void)
{
    sk_surface *large = sk_create(267, 16, 0), *small = sk_create(251, 8, 0);
    assert(large && small);
    for (int angle = 0; angle < 360; angle += 90) {
        for (unsigned flags = 0; flags < 4; ++flags) {
            assert(sk_raster_draw(large, &source, NULL, 0, 0, 267, 16, angle, flags) == SK_OK);
            assert(sk_raster_draw(small, &source, NULL, -8, -4, 267, 16, angle, flags) == SK_OK);
            for (int y = 0; y < 8; ++y)
                assert(!memcmp(sk_pixels(large) + (y + 4) * 267 + 8, sk_pixels(small) + y * 251, 251));
        }
    }
    sk_destroy(small);
    sk_destroy(large);
}

static void invalid_inputs(void)
{
    sk_surface *s = sk_create(3, 4, 0);
    assert(s && sk_present(s, SK_PAGE, submit, s) == SK_OK);
    const sk_gray8 invalid[] = {
        {NULL, 1, 1, 1, 1}, {data, 0, 1, 1, 1}, {data, sizeof data, 4, 3, 3},
        {data, sizeof data - 1, 4, 3, 5}, {data, sizeof data, 0, 1, 0},
        {data, sizeof data, 1, 0, 1}, {data, sizeof data, 1, UINT32_MAX, UINT32_MAX},
        {sk_pixels(s), 12, 3, 4, 3}, {sk_pixels(s) + 1, 11, 2, 4, 3}
    };
    for (size_t i = 0; i < sizeof invalid / sizeof *invalid; ++i)
        assert(sk_raster_draw(s, &invalid[i], NULL, 0, 0, 3, 4, 0, SK_NEAREST) == SK_INVALID);
    const sk_rect bad[] = {{0,0,0,1}, {1,0,4,2}, {0,UINT32_MAX,1,1}, {1,1,UINT32_MAX,1}};
    for (size_t i = 0; i < sizeof bad / sizeof *bad; ++i)
        assert(sk_raster_draw(s, &source, &bad[i], 0, 0, 3, 4, 0, SK_NEAREST) == SK_INVALID);
    assert(sk_raster_draw(NULL, &source, NULL, 0, 0, 3, 4, 0, SK_NEAREST) == SK_INVALID);
    assert(sk_raster_draw(s, NULL, NULL, 0, 0, 3, 4, 0, SK_NEAREST) == SK_INVALID);
    assert(sk_raster_draw(s, &source, NULL, 0, 0, 3, 4, -90, SK_NEAREST) == SK_INVALID);
    assert(sk_raster_draw(s, &source, NULL, 0, 0, 3, 4, 0, 4) == SK_INVALID);
    assert(sk_raster_draw(s, &source, NULL, 0, 0, 3, 0, 0, SK_NEAREST) == SK_IDLE);
    assert(sk_raster_draw(s, &source, NULL, INT32_MAX, 0, 3, 4, 0, SK_BILINEAR) == SK_IDLE);
    assert(sk_present(s, SK_UI, submit, s) == SK_IDLE);
    sk_destroy(s);
}

int main(void)
{
    rotations();
    fit();
    sampling();
    dithering();
    clipping();
    invalid_inputs();
    return 0;
}
