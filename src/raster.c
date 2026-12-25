// SPDX-License-Identifier: GPL-3.0-only
#include "sk_raster.h"

static int valid_source(const sk_gray8 *img, const sk_rect *crop, int degrees, sk_rect *r)
{
    if (!img || !img->pixels || !img->width || !img->height ||
        img->stride < img->width || img->size < img->width ||
        img->height - 1 > (img->size - img->width) / img->stride)
        return 0;
    if (degrees != 0 && degrees != 90 && degrees != 180 && degrees != 270)
        return 0;
    *r = crop ? *crop : (sk_rect){0, 0, img->width, img->height};
    return r->width && r->height &&
           r->width <= img->width && r->x <= img->width - r->width &&
           r->height <= img->height && r->y <= img->height - r->height;
}

static uint32_t scale_dimension(uint32_t side, uint32_t limit, uint32_t other)
{
    uint32_t result = (uint32_t)(((uint64_t)side * limit + other / 2) / other);
    return result ? result : 1;
}

int sk_raster_fit(const sk_gray8 *image, const sk_rect *crop, int degrees,
                  uint32_t width, uint32_t height, sk_rect *out)
{
    sk_rect r;
    if (!out || !width || !height || !valid_source(image, crop, degrees, &r))
        return SK_INVALID;
    int swap = degrees == 90 || degrees == 270;
    uint32_t w = swap ? r.height : r.width, h = swap ? r.width : r.height;
    if ((uint64_t)w * height > (uint64_t)h * width) {
        h = scale_dimension(h, width, w);
        w = width;
    } else {
        w = scale_dimension(w, height, h);
        h = height;
    }
    *out = (sk_rect){(width - w) / 2, (height - h) / 2, w, h};
    return SK_OK;
}

typedef struct {
    uint32_t count, pitch, extent;
    int reversed;
} axis;

typedef struct {
    size_t first, second;
    uint32_t weight;
} sample;

static size_t offset(axis a, uint32_t i)
{
    return (size_t)(a.reversed ? a.count - 1 - i : i) * a.pitch;
}

/* Split (i+0.5)*count/extent into integer and fractional parts before
 * multiplying by 256. Even a UINT32_MAX-sized destination fits in uint64_t. */
static sample map_pixel(axis a, uint32_t i, int bilinear)
{
    uint64_t n = (uint64_t)i * a.count + a.count / 2;
    uint32_t center = (uint32_t)(n / a.extent);
    if (!bilinear) return (sample){offset(a, center), 0, 0};
    uint32_t f = (uint32_t)(((n % a.extent) * 256 + (a.count % 2) * 128 +
                               a.extent / 2) / a.extent);
    /* The interpolation grid starts at the center of the first pixel. */
    uint32_t lo = center, hi = center;
    if (f < 128) {
        if (lo) --lo;
        f += 128;
    } else {
        if (hi < a.count - 1) ++hi;
        f -= 128;
    }
    return (sample){offset(a, lo), offset(a, hi), f};
}

static uint8_t interpolate(const uint8_t *base, sample x, sample y)
{
    const uint8_t *a = base + y.first, *b = base + y.second;
    uint32_t p = a[x.first] * (256 - x.weight) + a[x.second] * x.weight;
    uint32_t q = b[x.first] * (256 - x.weight) + b[x.second] * x.weight;
    return (uint8_t)((p * (256 - y.weight) + q * y.weight + 32768) >> 16);
}

static uint8_t dither(uint8_t v, uint32_t x, uint32_t y)
{
    static const uint8_t bayer[4][4] = {
        {0, 8, 2, 10}, {12, 4, 14, 6}, {3, 11, 1, 9}, {15, 7, 13, 5}
    };
    unsigned gray = v / 17;
    if (v % 17 * 32 > (2 * bayer[y % 4][x % 4] + 1) * 17) ++gray;
    return (uint8_t)(gray * 17);
}

static uint32_t clip_edge(int64_t edge, uint32_t limit)
{
    if (edge <= 0) return 0;
    return edge < limit ? (uint32_t)edge : limit;
}

static int overlaps(const sk_gray8 *img, const sk_surface *s)
{
    uintptr_t src = (uintptr_t)img->pixels, dst = (uintptr_t)sk_pixels(s);
    size_t span = (size_t)(img->height - 1) * img->stride + img->width;
    if (src < dst) return dst - src < span;
    return src - dst < (size_t)sk_width(s) * sk_height(s);
}

int sk_raster_draw(sk_surface *s, const sk_gray8 *image, const sk_rect *crop,
                   int32_t x, int32_t y, uint32_t width, uint32_t height,
                   int degrees, unsigned flags)
{
    sk_rect r;
    if (!s || (flags & ~(unsigned)(SK_BILINEAR | SK_DITHER16)) ||
        !valid_source(image, crop, degrees, &r) || overlaps(image, s))
        return SK_INVALID;
    uint32_t left = clip_edge(x, sk_width(s)), top = clip_edge(y, sk_height(s));
    uint32_t right = clip_edge((int64_t)x + width, sk_width(s));
    uint32_t bottom = clip_edge((int64_t)y + height, sk_height(s));
    if (left >= right || top >= bottom) return SK_IDLE;

    size_t start = (size_t)r.y * image->stride + r.x;
    const uint8_t *base = image->pixels + start;
    if (!degrees && width == r.width && height == r.height && !(flags & SK_DITHER16))
        return sk_blit(s, x, y, width, height, base, image->size - start, image->stride);

    int swap = degrees == 90 || degrees == 270;
    axis horizontal = {swap ? r.height : r.width, swap ? image->stride : 1,
                       width, degrees == 90 || degrees == 180};
    axis vertical = {swap ? r.width : r.height, swap ? 1 : image->stride,
                     height, degrees == 180 || degrees == 270};
    int bilinear = flags & SK_BILINEAR;
    /* Reuse horizontal offsets over all rows, even on a very wide image.
     * Fixed scratch space keeps RAM independent of input and output sizes. */
    enum { BLOCK = 128 };
    sample columns[BLOCK];
    uint8_t row[BLOCK];
    for (uint32_t bx = left; bx < right; bx += BLOCK) {
        uint32_t n = right - bx < BLOCK ? right - bx : BLOCK;
        for (uint32_t j = 0; j < n; ++j)
            columns[j] = map_pixel(horizontal, (uint32_t)((int64_t)bx + j - x), bilinear);
        for (uint32_t by = top; by < bottom; ++by) {
            sample sy = map_pixel(vertical, (uint32_t)((int64_t)by - y), bilinear);
            for (uint32_t j = 0; j < n; ++j) {
                uint8_t v = bilinear ? interpolate(base, columns[j], sy)
                                     : base[sy.first + columns[j].first];
                row[j] = flags & SK_DITHER16 ? dither(v, bx + j, by) : v;
            }
            int result = sk_blit(s, (int32_t)bx, (int32_t)by, n, 1, row, n, n);
            if (result != SK_OK) return result;
        }
    }
    return SK_OK;
}
