// SPDX-License-Identifier: GPL-3.0-only
#ifndef SK_TEXT_H
#define SK_TEXT_H
#include "sakurakit.h"
#ifdef __cplusplus
extern "C" {
#endif

typedef struct sk_font sk_font;
typedef struct sk_text_metrics {
    int32_t advance;   /* Horizontal pen displacement, including spaces. */
    int32_t left, top; /* Glyph bitmap bounds relative to (x, baseline). */
    uint32_t width, height, glyphs;
} sk_text_metrics;

/* One scalable Unicode face per handle. Single-threaded; size 1..256 pixels. */
sk_font *sk_text_open(const char *path, uint32_t pixel_height);
void sk_text_close(sk_font *font);

/* One UTF-8 run of up to 4096 bytes. No wrapping, bidi splitting or fallback.
 * Bounds are in pixels; positive y points down. On error out is unchanged. */
int sk_text_measure(sk_font *font, const char *utf8, sk_text_metrics *out);

/* Blend antialiased glyphs onto the surface, clipped at all four edges.
 * SK_IDLE when no visible pixels change. Does not present the surface. */
int sk_text_draw(sk_surface *s, sk_font *font, const char *utf8,
                 int32_t x, int32_t baseline, uint8_t gray);

/* Nonzero if the font maps the codepoint, for choosing a fallback font. */
int sk_text_has(const sk_font *font, uint32_t codepoint);
/* Pixels from the top of a line to its baseline, and between baselines. */
int sk_text_line(const sk_font *font, int32_t *ascender, int32_t *height);

#ifdef __cplusplus
}
#endif
#endif
