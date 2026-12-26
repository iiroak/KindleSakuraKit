// SPDX-License-Identifier: GPL-3.0-only
#include "sk_vector.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define NANOSVG_IMPLEMENTATION
#define NANOSVGRAST_IMPLEMENTATION
/* Third-party code, kept as published. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wsign-compare"
#include "../third_party/nanosvg/nanosvg.h"
#include "../third_party/nanosvg/nanosvgrast.h"
#pragma GCC diagnostic pop

enum { MAX_SIDE = 16384, MAX_SVG = 1 << 20 };

/* The source pixels behind one destination pixel; weights are in 1/256. */
typedef struct span {
    uint32_t first, count, total;
    uint32_t offset;
} span;

static int make_spans(uint32_t src, uint32_t dst, span **spans, uint16_t **weights)
{
    uint32_t per = src / dst + 3;
    *spans = malloc(dst * sizeof(**spans));
    *weights = malloc((size_t)dst * per * sizeof(**weights));
    if (!*spans || !*weights) return -1;
    uint32_t used = 0;
    for (uint32_t i = 0; i < dst; ++i) {
        span *s = &(*spans)[i];
        s->offset = used;
        if (src >= dst) {
            uint64_t a = (uint64_t)i * src * 256 / dst, b = (uint64_t)(i + 1) * src * 256 / dst;
            s->first = (uint32_t)(a >> 8);
            s->count = (uint32_t)((b - 1) >> 8) - s->first + 1;
            s->total = (uint32_t)(b - a);
            for (uint32_t k = 0; k < s->count; ++k) {
                uint64_t lo = (uint64_t)(s->first + k) * 256, hi = lo + 256;
                (*weights)[used++] = (uint16_t)((hi < b ? hi : b) - (lo > a ? lo : a));
            }
        } else {
            int64_t at = (int64_t)(2 * i + 1) * src * 256 / (2 * (int64_t)dst) - 128;
            if (at < 0) at = 0;
            uint32_t first = (uint32_t)(at >> 8), frac = (uint32_t)(at & 255);
            if (first >= src - 1) { first = src - 1; frac = 0; }
            s->first = first;
            s->count = frac ? 2 : 1;
            s->total = 256;
            (*weights)[used++] = (uint16_t)(256 - frac);
            if (frac) (*weights)[used++] = (uint16_t)frac;
        }
    }
    return 0;
}

int sk_scale_gray(const uint8_t *src, uint32_t sw, uint32_t sh, uint32_t sstride,
                  uint8_t *dst, uint32_t dw, uint32_t dh, uint32_t dstride)
{
    if (!src || !dst || !sw || !sh || !dw || !dh || sw > MAX_SIDE || sh > MAX_SIDE ||
        dw > MAX_SIDE || dh > MAX_SIDE || sstride < sw || dstride < dw)
        return SK_INVALID;
    if (sw == dw && sh == dh) {
        for (uint32_t y = 0; y < dh; ++y)
            memcpy(dst + (size_t)y * dstride, src + (size_t)y * sstride, dw);
        return SK_OK;
    }
    span *xs = NULL, *ys = NULL;
    uint16_t *xw = NULL, *yw = NULL;
    uint64_t *sum = malloc(dw * sizeof(*sum));
    int rc = SK_NOMEM;
    if (!sum || make_spans(sw, dw, &xs, &xw) || make_spans(sh, dh, &ys, &yw)) goto done;
    for (uint32_t y = 0; y < dh; ++y) {
        memset(sum, 0, dw * sizeof(*sum));
        for (uint32_t j = 0; j < ys[y].count; ++j) {
            const uint8_t *row = src + (size_t)(ys[y].first + j) * sstride;
            uint32_t wy = yw[ys[y].offset + j];
            for (uint32_t x = 0; x < dw; ++x) {
                const uint16_t *w = xw + xs[x].offset;
                const uint8_t *p = row + xs[x].first;
                uint32_t acc = 0;
                for (uint32_t k = 0; k < xs[x].count; ++k) acc += (uint32_t)p[k] * w[k];
                sum[x] += (uint64_t)acc * wy;
            }
        }
        for (uint32_t x = 0; x < dw; ++x) {
            uint64_t total = (uint64_t)xs[x].total * ys[y].total;
            dst[(size_t)y * dstride + x] = (uint8_t)((sum[x] + total / 2) / total);
        }
    }
    rc = SK_OK;
done:
    free(sum);
    free(xs);
    free(ys);
    free(xw);
    free(yw);
    return rc;
}

int sk_svg_render(const char *svg, size_t length, uint32_t w, uint32_t h,
                  uint8_t *gray, uint8_t *alpha)
{
    if (!svg || !length || length > MAX_SVG || !w || !h || w > 2048 || h > 2048 ||
        !gray || !alpha)
        return SK_INVALID;
    char *copy = malloc(length + 1); /* the parser writes into its input */
    if (!copy) return SK_NOMEM;
    memcpy(copy, svg, length);
    copy[length] = '\0';
    NSVGimage *image = nsvgParse(copy, "px", 96.0f);
    free(copy);
    if (!image || image->width <= 0 || image->height <= 0) {
        if (image) nsvgDelete(image);
        return SK_BACKEND;
    }
    NSVGrasterizer *r = nsvgCreateRasterizer();
    uint8_t *rgba = malloc((size_t)w * h * 4);
    int rc = SK_NOMEM;
    if (r && rgba) {
        float sx = (float)w / image->width, sy = (float)h / image->height;
        float scale = sx < sy ? sx : sy;
        nsvgRasterize(r, image, ((float)w - image->width * scale) / 2,
                      ((float)h - image->height * scale) / 2, scale, rgba,
                      (int)w, (int)h, (int)w * 4);
        for (size_t i = 0; i < (size_t)w * h; ++i) {
            const uint8_t *p = rgba + i * 4;
            gray[i] = (uint8_t)((p[0] * 77 + p[1] * 150 + p[2] * 29) >> 8);
            alpha[i] = p[3];
        }
        rc = SK_OK;
    }
    free(rgba);
    if (r) nsvgDeleteRasterizer(r);
    nsvgDelete(image);
    return rc;
}
