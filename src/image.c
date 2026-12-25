// SPDX-License-Identifier: GPL-3.0-only
#include "sk_image.h"
#include <png.h>
#include <stdlib.h>
#include <string.h>
#include <turbojpeg.h>
#include <webp/decode.h>

struct sk_image {
    sk_gray8 view;
    uint8_t data[];
};

enum { MAX_INPUT = 32 * 1024 * 1024, MAX_SIDE = 32768, MAX_PIXELS = 48 * 1024 * 1024 };

static int dimensions(uint32_t w, uint32_t h)
{
    return w && h && w <= MAX_SIDE && h <= MAX_SIDE && w <= MAX_PIXELS / h;
}

static sk_image *allocate(uint32_t w, uint32_t h, size_t budget, size_t channels)
{
    if (!dimensions(w, h) || w > budget / channels / h) return NULL;
    size_t n = (size_t)w * h;
    sk_image *im = malloc(sizeof(*im) + n * channels);
    if (im) im->view = (sk_gray8){im->data, n, w, h, w};
    return im;
}

/* Exact power-of-two reduction avoids two interpolations. Stop before either
 * dimension would be too small for the aspect-fitted viewport. */
static unsigned divisor(unsigned w, unsigned h, unsigned vw, unsigned vh)
{
    unsigned d = 1;
    while (d < 8 && (w >= vw * d * 2 || h >= vh * d * 2)) d *= 2;
    return d;
}

static sk_image *jpeg_gray(const uint8_t *data, size_t n, unsigned vw, unsigned vh, size_t budget)
{
    tjhandle decoder = tjInitDecompress();
    if (!decoder) return NULL;
    int w, h, subsampling, color;
    sk_image *im = NULL;
    if (tjDecompressHeader3(decoder, data, n, &w, &h, &subsampling, &color) ||
        w <= 0 || h <= 0 || !dimensions((unsigned)w, (unsigned)h) ||
        color == TJCS_CMYK || color == TJCS_YCCK) goto done;
    unsigned d = divisor((unsigned)w, (unsigned)h, vw, vh);
    int count = 0;
    tjscalingfactor *factors = tjGetScalingFactors(&count);
    for (int i = 0; factors && i < count; ++i) {
        tjscalingfactor f = factors[i];
        if (f.num != 1 || f.denom != (int)d) continue;
        int dw = TJSCALED(w, f), dh = TJSCALED(h, f);
        im = allocate((unsigned)dw, (unsigned)dh, budget, 1);
        if (im && tjDecompress2(decoder, data, n, im->data, dw, dw, dh,
                                TJPF_GRAY, TJFLAG_STOPONWARNING)) {
            free(im);
            im = NULL;
        }
        break;
    }
done:
    tjDestroy(decoder);
    return im;
}

static sk_image *png_gray(const uint8_t *data, size_t n, size_t budget)
{
    png_image src = {.version = PNG_IMAGE_VERSION};
    png_color white = {255, 255, 255};
    sk_image *im = NULL;
    if (png_image_begin_read_from_memory(&src, data, n)) {
        src.format = PNG_FORMAT_GRAY;
        im = allocate(src.width, src.height, budget, 1);
        if (im && !png_image_finish_read(&src, &white, im->data, 0, NULL)) {
            free(im);
            im = NULL;
        }
    }
    png_image_free(&src);
    return im;
}

static sk_image *webp_gray(const uint8_t *data, size_t n, unsigned vw, unsigned vh, size_t budget)
{
    WebPDecoderConfig cfg;
    if (!WebPInitDecoderConfig(&cfg) ||
        WebPGetFeatures(data, n, &cfg.input) != VP8_STATUS_OK || cfg.input.has_animation)
        return NULL;
    unsigned w = (unsigned)cfg.input.width, h = (unsigned)cfg.input.height;
    if (!dimensions(w, h)) return NULL;
    unsigned d = divisor(w, h, vw, vh);
    w = (w + d - 1) / d;
    h = (h + d - 1) / d;
    int has_alpha = cfg.input.has_alpha;
    size_t channels = has_alpha ? 4u : 3u;
    sk_image *im = allocate(w, h, budget, channels);
    if (!im) return NULL;
    cfg.options.use_scaling = d != 1;
    cfg.options.scaled_width = (int)w;
    cfg.options.scaled_height = (int)h;
    cfg.output.colorspace = has_alpha ? MODE_RGBA : MODE_RGB;
    cfg.output.is_external_memory = 1;
    cfg.output.u.RGBA.rgba = im->data;
    cfg.output.u.RGBA.stride = (int)(channels * w);
    cfg.output.u.RGBA.size = im->view.size * channels;
    VP8StatusCode status = WebPDecode(data, n, &cfg);
    WebPFreeDecBuffer(&cfg.output);
    if (status != VP8_STATUS_OK) {
        free(im);
        return NULL;
    }
    if (has_alpha) {
        for (size_t i = 0; i < im->view.size; ++i) {
            const uint8_t *c = im->data + i * 4;
            unsigned gray = (77u * c[0] + 150u * c[1] + 29u * c[2] + 128u) >> 8;
            im->data[i] = (uint8_t)((gray * c[3] + 255u * (255u - c[3]) + 127u) / 255u);
        }
    } else {
        for (size_t i = 0; i < im->view.size; ++i) {
            const uint8_t *c = im->data + i * 3;
            im->data[i] = (uint8_t)((77u * c[0] + 150u * c[1] + 29u * c[2] + 128u) >> 8);
        }
    }
    sk_image *compact = realloc(im, sizeof(*im) + im->view.size);
    if (compact) im = compact;
    im->view.pixels = im->data;
    return im;
}

sk_image *sk_image_decode(const uint8_t *data, size_t size, uint32_t vw,
                          uint32_t vh, size_t budget)
{
    if (!data || size < 12 || size > MAX_INPUT || !dimensions(vw, vh) || !budget) return NULL;
    if (budget > MAX_PIXELS) budget = MAX_PIXELS;
    if (data[0] == 0xff && data[1] == 0xd8)
        return jpeg_gray(data, size, vw, vh, budget);
    if (!png_sig_cmp(data, 0, 8)) return png_gray(data, size, budget);
    if (!memcmp(data, "RIFF", 4) && !memcmp(data + 8, "WEBP", 4))
        return webp_gray(data, size, vw, vh, budget);
    return NULL;
}

const sk_gray8 *sk_image_view(const sk_image *im) { return im ? &im->view : NULL; }
void sk_image_destroy(sk_image *im) { free(im); }
