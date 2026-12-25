// SPDX-License-Identifier: GPL-3.0-only
#include "sk_vector.h"

#undef NDEBUG
#include <assert.h>
#include <string.h>

static void scale(void)
{
    static const uint8_t src[] = {0, 200, 100, 100, 99,
                                  0, 200, 100, 100, 99};
    uint8_t dst[8];
    assert(sk_scale_gray(src, 4, 2, 5, dst, 2, 1, 2) == SK_OK);
    assert(dst[0] == 100 && dst[1] == 100); /* area average */
    memset(dst, 7, sizeof dst);
    assert(sk_scale_gray(src, 4, 2, 5, dst, 4, 2, 4) == SK_OK);
    assert(!memcmp(dst, src, 4) && !memcmp(dst + 4, src + 5, 4));
    assert(sk_scale_gray(src, 1, 1, 1, dst, 4, 2, 4) == SK_OK);
    assert(dst[0] == 0 && dst[7] == 0);
    assert(sk_scale_gray(src, 0, 2, 5, dst, 2, 1, 2) == SK_INVALID);
    assert(sk_scale_gray(src, 4, 2, 3, dst, 2, 1, 2) == SK_INVALID);
    assert(sk_scale_gray(src, 4, 2, 5, dst, 2, 1, 1) == SK_INVALID);
}

static void svg(void)
{
    static const char box[] =
        "<svg width='4' height='2'><rect x='0' y='0' width='2' height='2'/></svg>";
    uint8_t gray[32], alpha[32];
    /* 8x4: the drawing keeps its ratio and fills the plane. */
    assert(sk_svg_render(box, sizeof box - 1, 8, 4, gray, alpha) == SK_OK);
    assert(alpha[8 + 1] == 255 && gray[8 + 1] == 0 && alpha[8 + 6] == 0);
    /* 4x8: centred, with empty bands above and below. */
    assert(sk_svg_render(box, sizeof box - 1, 4, 8, gray, alpha) == SK_OK);
    assert(alpha[0] == 0 && alpha[4 * 7] == 0 && alpha[4 * 3] == 255);
    assert(sk_svg_render("no", 2, 4, 4, gray, alpha) == SK_BACKEND);
    assert(sk_svg_render(box, sizeof box - 1, 4096, 4, gray, alpha) == SK_INVALID);
    assert(sk_svg_render(NULL, 1, 4, 4, gray, alpha) == SK_INVALID);
}

int main(void)
{
    scale();
    svg();
    return 0;
}
