// SPDX-License-Identifier: GPL-3.0-only
#include "sk_text.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb-ft.h>
#include <stdlib.h>
#include <stddef.h>

#define LOAD_FLAGS (FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING)
enum { MAX_BYTES = 4096, MAX_GLYPHS = 8192, MAX_PX = 256, MAX_BITMAP = 2048 };

struct sk_font {
    FT_Library library;
    FT_Face face;
    hb_font_t *font;
    hb_buffer_t *buffer;
};

void sk_text_close(sk_font *f)
{
    if (!f) return;
    if (f->buffer) hb_buffer_destroy(f->buffer);
    if (f->font) hb_font_destroy(f->font);
    if (f->face) FT_Done_Face(f->face);
    if (f->library) FT_Done_FreeType(f->library);
    free(f);
}

sk_font *sk_text_open(const char *path, uint32_t height)
{
    if (!path || !*path || !height || height > MAX_PX) return NULL;
    sk_font *f = calloc(1, sizeof(*f));
    if (!f) return NULL;
    if (FT_Init_FreeType(&f->library) || FT_New_Face(f->library, path, 0, &f->face) ||
        !FT_IS_SCALABLE(f->face) || FT_Select_Charmap(f->face, FT_ENCODING_UNICODE) ||
        FT_Set_Pixel_Sizes(f->face, 0, height)) goto fail;
    f->font = hb_ft_font_create_referenced(f->face);
    f->buffer = hb_buffer_create();
    if (f->font == hb_font_get_empty() || !hb_buffer_allocation_successful(f->buffer)) goto fail;
    hb_ft_font_set_load_flags(f->font, LOAD_FLAGS);
    return f;
fail:
    sk_text_close(f);
    return NULL;
}

static int shape(sk_font *f, const char *text)
{
    int length = 0;
    while (length <= MAX_BYTES && text[length]) ++length;
    if (length > MAX_BYTES) return SK_INVALID;

    hb_buffer_t *buf = f->buffer;
    hb_buffer_reset(buf);
    /* An impossible scalar distinguishes malformed bytes from literal U+FFFD. */
    hb_buffer_set_replacement_codepoint(buf, 0x110000);
    hb_buffer_add_utf8(buf, text, length, 0, length);
    if (!hb_buffer_allocation_successful(buf)) return SK_BACKEND;
    unsigned count;
    const hb_glyph_info_t *chars = hb_buffer_get_glyph_infos(buf, &count);
    for (unsigned i = 0; i < count; ++i) {
        uint32_t c = chars[i].codepoint;
        if (c > 0x10FFFF || c < 32 || (c >= 127 && c <= 159) ||
            c == 0x2028 || c == 0x2029) return SK_INVALID;
    }
    hb_buffer_guess_segment_properties(buf);
    if (!hb_shape_full(f->font, buf, NULL, 0, NULL) || !hb_buffer_allocation_successful(buf))
        return SK_BACKEND;
    return hb_buffer_get_length(buf) <= MAX_GLYPHS ? SK_OK : SK_INVALID;
}

/* Convert HarfBuzz positions from FreeType's 26.6 units once per glyph. */
static int64_t px(int64_t v) { return v < 0 ? -((-v + 32) / 64) : (v + 32) / 64; }

static int blend(sk_surface *s, const FT_Bitmap *bm, int64_t x, int64_t y, uint8_t gray)
{
    int64_t right = x + bm->width, bottom = y + bm->rows;
    if (right > sk_width(s)) right = sk_width(s);
    if (bottom > sk_height(s)) bottom = sk_height(s);
    int64_t left = x < 0 ? 0 : x, top = y < 0 ? 0 : y;
    if (left >= right || top >= bottom) return SK_IDLE;

    const uint8_t *base = bm->buffer;
    if (bm->pitch < 0) base -= (ptrdiff_t)(bm->rows - 1) * bm->pitch;
    uint8_t line[MAX_PX];
    int status = SK_IDLE;
    for (int64_t row = top; row < bottom; ++row) {
        const uint8_t *mask = base + (row - y) * bm->pitch;
        const uint8_t *dst = sk_pixels(s) + row * sk_width(s);
        for (int64_t col = left; col < right; col += MAX_PX) {
            uint32_t n = right - col > MAX_PX ? MAX_PX : (uint32_t)(right - col);
            uint32_t first = n, end = 0;
            for (uint32_t k = 0; k < n; ++k) {
                uint32_t a = mask[col + k - x];
                uint32_t old = dst[col + k];
                line[k] = (uint8_t)((a * gray + (255 - a) * old + 127) / 255);
                if (line[k] != old) {
                    if (first == n) first = k;
                    end = k + 1;
                }
            }
            if (end) {
                status = sk_blit(s, (int32_t)(col + first), (int32_t)row, end - first, 1,
                                 line + first, end - first, end - first);
                if (status != SK_OK) return status;
            }
        }
    }
    return status;
}

static int run(sk_font *f, const char *text, sk_text_metrics *out, sk_surface *s,
               int32_t x, int32_t baseline, uint8_t gray)
{
    if (!f || !text) return SK_INVALID;
    int rc = shape(f, text);
    if (rc != SK_OK) return rc;
    unsigned count;
    const hb_glyph_info_t *info = hb_buffer_get_glyph_infos(f->buffer, &count);
    const hb_glyph_position_t *pos = hb_buffer_get_glyph_positions(f->buffer, NULL);
    if (count && (!info || !pos)) return SK_BACKEND;
    int64_t pen_x = 0, pen_y = 0;
    int64_t left = INT64_MAX, top = INT64_MAX, right = INT64_MIN, bottom = INT64_MIN;
    int painted = SK_IDLE;
    for (unsigned i = 0; i < count; ++i) {
        if (FT_Load_Glyph(f->face, info[i].codepoint, LOAD_FLAGS)) return SK_BACKEND;
        FT_GlyphSlot slot = f->face->glyph;
        if (slot->metrics.width > MAX_BITMAP * 64 || slot->metrics.height > MAX_BITMAP * 64 ||
            FT_Render_Glyph(slot, FT_RENDER_MODE_NORMAL)) return SK_BACKEND;
        const FT_Bitmap *bm = &slot->bitmap;
        int64_t gx = px(pen_x + pos[i].x_offset) + slot->bitmap_left;
        int64_t gy = -px(pen_y + pos[i].y_offset) - slot->bitmap_top;
        pen_x += pos[i].x_advance;
        pen_y += pos[i].y_advance;
        if (!bm->width || !bm->rows) continue;
        if (bm->pixel_mode != FT_PIXEL_MODE_GRAY || bm->num_grays != 256 ||
            bm->width > MAX_BITMAP || bm->rows > MAX_BITMAP) return SK_BACKEND;
        if (gx < left) left = gx;
        if (gy < top) top = gy;
        if (gx + bm->width > right) right = gx + bm->width;
        if (gy + bm->rows > bottom) bottom = gy + bm->rows;
        if (s) {
            rc = blend(s, bm, gx + x, gy + baseline, gray);
            if (rc < 0) return rc;
            if (rc == SK_OK) painted = SK_OK;
        }
    }
    if (!out) return painted;
    int64_t advance = px(pen_x);
    if (advance < INT32_MIN || advance > INT32_MAX) return SK_INVALID;
    sk_text_metrics result = {.advance = (int32_t)advance, .glyphs = count};
    if (left < right) {
        if (left < INT32_MIN || top < INT32_MIN || right > INT32_MAX || bottom > INT32_MAX)
            return SK_INVALID;
        result.left = (int32_t)left;
        result.top = (int32_t)top;
        result.width = (uint32_t)(right - left);
        result.height = (uint32_t)(bottom - top);
    }
    *out = result;
    return SK_OK;
}

int sk_text_measure(sk_font *f, const char *text, sk_text_metrics *out)
{
    if (!out) return SK_INVALID;
    return run(f, text, out, NULL, 0, 0, 0);
}

int sk_text_draw(sk_surface *s, sk_font *f, const char *text,
                 int32_t x, int32_t baseline, uint8_t gray)
{
    if (!s) return SK_INVALID;
    return run(f, text, NULL, s, x, baseline, gray);
}
