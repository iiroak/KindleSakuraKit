// SPDX-License-Identifier: GPL-3.0-only
#include "sk_text.h"
#include "sk_mem.h"

#include <ft2build.h>
#include FT_FREETYPE_H
#include <hb-ft.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>

#define LOAD_FLAGS (FT_LOAD_NO_BITMAP | FT_LOAD_NO_HINTING)
enum {
    MAX_BYTES = 4096,
    MAX_GLYPHS = 8192,
    MAX_PX = 256,
    MAX_BITMAP = 2048,
    GLYPH_CACHE_BYTES = 256u * 1024u,
    GLYPH_CACHE_ENTRIES = 512u,
    GLYPH_CACHE_MAX_PIXELS = 65536u
};

typedef struct glyph_entry {
    int32_t left;
    int32_t top;
    uint32_t width;
    uint32_t height;
    uint8_t pixels[];
} glyph_entry;

struct sk_font {
    FT_Library library;
    FT_Face face;
    hb_font_t *font;
    hb_buffer_t *buffer;
    sk_cache *glyphs;
};

static void glyph_free(void *user, void *value, size_t bytes)
{
    (void)user;
    (void)bytes;
    free(value);
}

void sk_text_close(sk_font *f)
{
    if (!f) return;
    sk_cache_destroy(f->glyphs);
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
    f->glyphs = sk_cache_create(GLYPH_CACHE_BYTES, GLYPH_CACHE_ENTRIES, glyph_free, NULL);
    if (f->font == hb_font_get_empty() || !hb_buffer_allocation_successful(f->buffer) || !f->glyphs)
        goto fail;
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

static int blend(sk_surface *s, const uint8_t *base, uint32_t width, uint32_t rows,
                 ptrdiff_t pitch, int64_t x, int64_t y, uint8_t gray)
{
    int64_t right = x + (int64_t)width, bottom = y + (int64_t)rows;
    if (right > sk_width(s)) right = sk_width(s);
    if (bottom > sk_height(s)) bottom = sk_height(s);
    int64_t left = x < 0 ? 0 : x, top = y < 0 ? 0 : y;
    if (left >= right || top >= bottom) return SK_IDLE;

    uint8_t line[MAX_PX];
    int status = SK_IDLE;
    for (int64_t row = top; row < bottom; ++row) {
        const uint8_t *mask = base + (row - y) * pitch;
        const uint8_t *dst = sk_pixels(s) + (size_t)row * sk_width(s);
        for (int64_t col = left; col < right; col += MAX_PX) {
            uint32_t n = right - col > MAX_PX ? MAX_PX : (uint32_t)(right - col);
            uint32_t first = n, end = 0;
            for (uint32_t k = 0; k < n; ++k) {
                uint32_t a = mask[col + k - x];
                uint32_t old = dst[col + k];
                line[k] = (uint8_t)((a * gray + (255u - a) * old + 127u) / 255u);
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

static void cache_glyph(sk_font *f, uint32_t gid, int32_t left, int32_t top,
                        const FT_Bitmap *bm, const uint8_t *base)
{
    uint32_t w = bm->width, h = bm->rows;
    if ((uint64_t)w * h > GLYPH_CACHE_MAX_PIXELS) return;
    size_t n = (size_t)w * h;
    size_t total = sizeof(glyph_entry) + n;
    if (total > GLYPH_CACHE_BYTES) return;
    glyph_entry *ge = malloc(total);
    if (!ge) return;
    ge->left = left;
    ge->top = top;
    ge->width = w;
    ge->height = h;
    for (uint32_t row = 0; row < h; ++row)
        memcpy(ge->pixels + (size_t)row * w, base + (ptrdiff_t)row * bm->pitch, w);
    if (sk_cache_put(f->glyphs, gid, ge, total) != SK_OK)
        free(ge);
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
        uint32_t gid = info[i].codepoint;
        const glyph_entry *cached = sk_cache_get(f->glyphs, gid, NULL);
        int32_t bm_left, bm_top;
        uint32_t bm_w, bm_h;
        ptrdiff_t bm_pitch;
        const uint8_t *base = NULL;
        if (cached) {
            bm_left = cached->left;
            bm_top = cached->top;
            bm_w = cached->width;
            bm_h = cached->height;
            bm_pitch = (ptrdiff_t)bm_w;
            base = cached->pixels;
        } else {
            if (FT_Load_Glyph(f->face, gid, LOAD_FLAGS)) return SK_BACKEND;
            FT_GlyphSlot slot = f->face->glyph;
            if (slot->metrics.width > MAX_BITMAP * 64 || slot->metrics.height > MAX_BITMAP * 64 ||
                FT_Render_Glyph(slot, FT_RENDER_MODE_NORMAL)) return SK_BACKEND;
            const FT_Bitmap *bm = &slot->bitmap;
            bm_left = slot->bitmap_left;
            bm_top = slot->bitmap_top;
            bm_w = bm->width;
            bm_h = bm->rows;
            if (bm_w && bm_h) {
                if (bm->pixel_mode != FT_PIXEL_MODE_GRAY || bm->num_grays != 256 ||
                    bm_w > MAX_BITMAP || bm_h > MAX_BITMAP) return SK_BACKEND;
                base = bm->buffer;
                if (bm->pitch < 0) base -= (ptrdiff_t)(bm_h - 1) * bm->pitch;
                bm_pitch = bm->pitch;
                cache_glyph(f, gid, bm_left, bm_top, bm, base);
            } else {
                FT_Bitmap empty = {0};
                cache_glyph(f, gid, bm_left, bm_top, &empty, NULL);
            }
        }
        int64_t gx = px(pen_x + pos[i].x_offset) + bm_left;
        int64_t gy = -px(pen_y + pos[i].y_offset) - bm_top;
        pen_x += pos[i].x_advance;
        pen_y += pos[i].y_advance;
        if (!bm_w || !bm_h) continue;
        if (gx < left) left = gx;
        if (gy < top) top = gy;
        if (gx + (int64_t)bm_w > right) right = gx + (int64_t)bm_w;
        if (gy + (int64_t)bm_h > bottom) bottom = gy + (int64_t)bm_h;
        if (s) {
            rc = blend(s, base, bm_w, bm_h, bm_pitch, gx + x, gy + baseline, gray);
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

int sk_text_has(const sk_font *f, uint32_t codepoint)
{
    return f && FT_Get_Char_Index(f->face, codepoint) != 0;
}

int sk_text_line(const sk_font *f, int32_t *ascender, int32_t *height)
{
    if (!f || !ascender || !height) return SK_INVALID;
    *ascender = (int32_t)((f->face->size->metrics.ascender + 63) >> 6);
    *height = (int32_t)((f->face->size->metrics.height + 63) >> 6);
    return SK_OK;
}
