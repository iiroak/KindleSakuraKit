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

enum { MAX_INPUT = 32 * 1024 * 1024, MAX_SIDE = 65535, MAX_PIXELS = 48 * 1024 * 1024 };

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

/* Give back what the color channels took. */
static sk_image *compact(sk_image *im)
{
    sk_image *smaller = realloc(im, sizeof(*im) + im->view.size);
    if (smaller) im = smaller;
    im->view.pixels = im->data;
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

/* A warning about the file's wrapping, not its picture: junk between markers
 * and odd version numbers are common on the web and show fine. */
static int harmless(tjhandle decoder)
{
    if (tjGetErrorCode(decoder) != TJERR_WARNING) return 0;
    const char *why = tjGetErrorStr2(decoder);
    return strstr(why, "extraneous") || strstr(why, "JFIF") || strstr(why, "Adobe");
}

static sk_image *jpeg_gray(const uint8_t *data, size_t n, unsigned vw, unsigned vh, size_t budget)
{
    tjhandle decoder = tjInitDecompress();
    if (!decoder) return NULL;
    int w, h, subsampling, color;
    sk_image *im = NULL;
    if ((tjDecompressHeader3(decoder, data, n, &w, &h, &subsampling, &color) && !harmless(decoder)) ||
        w <= 0 || h <= 0 || !dimensions((unsigned)w, (unsigned)h)) goto done;
    /* TurboJPEG turns these into CMYK only. */
    int cmyk = color == TJCS_CMYK || color == TJCS_YCCK;
    unsigned d = divisor((unsigned)w, (unsigned)h, vw, vh);
    int count = 0;
    tjscalingfactor *factors = tjGetScalingFactors(&count);
    for (int i = 0; factors && i < count; ++i) {
        tjscalingfactor f = factors[i];
        if (f.num != 1 || f.denom != (int)d) continue;
        int dw = TJSCALED(w, f), dh = TJSCALED(h, f);
        im = allocate((unsigned)dw, (unsigned)dh, budget, cmyk ? 4 : 1);
        int pitch = cmyk ? dw * 4 : dw, format = cmyk ? TJPF_CMYK : TJPF_GRAY;
        if (im && tjDecompress2(decoder, data, n, im->data, dw, pitch, dh, format, TJFLAG_STOPONWARNING) &&
            (!harmless(decoder) ||
             (tjDecompress2(decoder, data, n, im->data, dw, pitch, dh, format, 0) && !harmless(decoder)))) {
            free(im);
            im = NULL;
        }
        if (im && cmyk) {
            /* Adobe files, in practice all of them, store the inks inverted. */
            for (size_t p = 0; p < im->view.size; ++p) {
                const uint8_t *c = im->data + p * 4;
                im->data[p] = (uint8_t)((77u * c[0] + 150u * c[1] + 29u * c[2]) * c[3] / 65280u);
            }
            im = compact(im);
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

static sk_image *webp_first_frame(const uint8_t *data, size_t n, unsigned vw, unsigned vh, size_t budget);

static sk_image *webp_gray(const uint8_t *data, size_t n, unsigned vw, unsigned vh, size_t budget)
{
    WebPDecoderConfig cfg;
    if (!WebPInitDecoderConfig(&cfg) ||
        WebPGetFeatures(data, n, &cfg.input) != VP8_STATUS_OK) return NULL;
    if (cfg.input.has_animation) return webp_first_frame(data, n, vw, vh, budget);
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
    return compact(im);
}

static uint32_t le(const uint8_t *p, int n)
{
    uint32_t v = 0;
    while (n--) v = v << 8 | p[n];
    return v;
}

/* First frame of an animation, rewrapped as a still file. */
static sk_image *webp_first_frame(const uint8_t *data, size_t n, unsigned vw, unsigned vh, size_t budget)
{
    size_t at = 12;
    while (at + 8 <= n) {
        size_t len = le(data + at + 4, 4);
        if (len > n - at - 8) return NULL;
        if (!memcmp(data + at, "ANMF", 4)) {
            if (len <= 16) return NULL;
            const uint8_t *frame = data + at + 8;
            size_t body = len - 16, size = 30 + body;
            uint8_t *still = malloc(size);
            if (!still) return NULL;
            memcpy(still, "RIFF\0\0\0\0WEBPVP8X\12\0\0\0\20\0\0\0", 24);
            for (int i = 0; i < 4; ++i) still[4 + i] = (uint8_t)((size - 8) >> (8 * i));
            memcpy(still + 24, frame + 6, 6); /* width and height, both minus one */
            memcpy(still + 30, frame + 16, body);
            sk_image *im = webp_gray(still, size, vw, vh, budget);
            free(still);
            return im;
        }
        at += 8 + len + (len & 1);
    }
    return NULL;
}

/* The LZW codes of a GIF frame, unpacked to palette indexes. */
static int gif_lzw(const uint8_t *data, size_t n, size_t at, uint8_t *out, size_t want)
{
    uint16_t prefix[4096];
    uint8_t suffix[4096], stack[4097];
    if (at >= n || data[at] < 2 || data[at] > 8) return 0;
    unsigned root = data[at++], clear = 1u << root, width = root + 1, next = clear + 2;
    unsigned block = 0, bits = 0, first = 0;
    uint32_t hold = 0;
    int previous = -1;
    size_t done = 0;
    for (unsigned i = 0; i < clear; ++i) suffix[i] = (uint8_t)i;
    while (done < want) {
        while (bits < width) {
            if (!block) {
                if (at >= n || !(block = data[at++]) || block > n - at) return 0;
            }
            hold |= (uint32_t)data[at++] << bits;
            bits += 8;
            --block;
        }
        unsigned code = hold & ((1u << width) - 1);
        hold >>= width;
        bits -= width;
        if (code == clear) {
            width = root + 1;
            next = clear + 2;
            previous = -1;
            continue;
        }
        if (code == clear + 1 || code > next || (code == next && previous < 0) ||
            (previous < 0 && code >= clear)) return 0;
        unsigned depth = 0, c = code;
        if (code == next) {
            stack[depth++] = (uint8_t)first;
            c = (unsigned)previous;
        }
        while (c >= clear) {
            stack[depth++] = suffix[c];
            c = prefix[c];
        }
        stack[depth++] = suffix[c];
        first = suffix[c];
        while (depth && done < want) out[done++] = stack[--depth];
        if (previous >= 0 && next < 4096) {
            prefix[next] = (uint16_t)previous;
            suffix[next++] = (uint8_t)first;
            if (next == 1u << width && width < 12) ++width;
        }
        previous = (int)code;
    }
    return 1;
}

/* First frame of a GIF, over white. */
static sk_image *gif_gray(const uint8_t *data, size_t n, size_t budget)
{
    if (n < 13) return NULL;
    unsigned w = le(data + 6, 2), h = le(data + 8, 2);
    const uint8_t *palette = data + 13;
    unsigned colors = data[10] & 0x80 ? 2u << (data[10] & 7) : 0;
    size_t at = 13 + 3 * (size_t)colors;
    int transparent = -1;
    while (at < n && data[at] == 0x21) { /* extensions */
        if (at + 8 <= n && data[at + 1] == 0xf9 && data[at + 2] >= 4 && (data[at + 3] & 1))
            transparent = data[at + 6];
        at += 2;
        while (at < n && data[at]) at += 1u + data[at];
        ++at;
    }
    if (at + 10 > n || data[at] != 0x2c) return NULL;
    unsigned fx = le(data + at + 1, 2), fy = le(data + at + 3, 2);
    unsigned fw = le(data + at + 5, 2), fh = le(data + at + 7, 2);
    unsigned flags = data[at + 9];
    at += 10;
    if (flags & 0x80) {
        palette = data + at;
        colors = 2u << (flags & 7);
        at += 3 * (size_t)colors;
    }
    if (at >= n || !colors || !dimensions(fw, fh)) return NULL;
    sk_image *im = allocate(w, h, budget, 1);
    uint8_t *indexes = malloc((size_t)fw * fh);
    if (!im || !indexes || !gif_lzw(data, n, at, indexes, (size_t)fw * fh)) {
        free(indexes);
        free(im);
        return NULL;
    }
    memset(im->data, 255, im->view.size);
    static const uint8_t start[] = {0, 4, 2, 1}, step[] = {8, 8, 4, 2};
    unsigned pass = 0, y = 0;
    for (unsigned row = 0; row < fh; ++row) {
        if (!(flags & 0x40)) {
            y = row;
        } else {
            while (y >= fh && pass < 3) y = start[++pass];
        }
        const uint8_t *from = indexes + (size_t)row * fw;
        for (unsigned x = 0; x < fw && fy + y < h && fx + x < w; ++x) {
            if (from[x] == transparent || from[x] >= colors) continue;
            const uint8_t *c = palette + 3u * from[x];
            im->data[(size_t)(fy + y) * w + fx + x] =
                (uint8_t)((77u * c[0] + 150u * c[1] + 29u * c[2] + 128u) >> 8);
        }
        if (flags & 0x40) y += step[pass];
    }
    free(indexes);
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
    if (!memcmp(data, "GIF8", 4)) return gif_gray(data, size, budget);
    return NULL;
}

const sk_gray8 *sk_image_view(const sk_image *im) { return im ? &im->view : NULL; }
void sk_image_destroy(sk_image *im) { free(im); }
