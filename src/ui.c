// SPDX-License-Identifier: GPL-3.0-only
#include "sk_ui.h"

#include <string.h>

/* Compact 5x7 ASCII bitmap font (columns packed as 7-bit LSB=top).
 * Covers printable ASCII 32..126 in 475 bytes with zero runtime dependencies. */
static const uint8_t font5x7[95][5] = {
    {0x00,0x00,0x00,0x00,0x00}, /*   */ {0x00,0x00,0x5F,0x00,0x00}, /* ! */
    {0x00,0x07,0x00,0x07,0x00}, /* " */ {0x14,0x7F,0x14,0x7F,0x14}, /* # */
    {0x24,0x2A,0x7F,0x2A,0x12}, /* $ */ {0x23,0x13,0x08,0x64,0x62}, /* % */
    {0x36,0x49,0x55,0x22,0x50}, /* & */ {0x00,0x05,0x03,0x00,0x00}, /* ' */
    {0x00,0x1C,0x22,0x41,0x00}, /* ( */ {0x00,0x41,0x22,0x1C,0x00}, /* ) */
    {0x14,0x08,0x3E,0x08,0x14}, /* * */ {0x08,0x08,0x3E,0x08,0x08}, /* + */
    {0x00,0x50,0x30,0x00,0x00}, /* , */ {0x08,0x08,0x08,0x08,0x08}, /* - */
    {0x00,0x60,0x60,0x00,0x00}, /* . */ {0x20,0x10,0x08,0x04,0x02}, /* / */
    {0x3E,0x51,0x49,0x45,0x3E}, /* 0 */ {0x00,0x42,0x7F,0x40,0x00}, /* 1 */
    {0x42,0x61,0x51,0x49,0x46}, /* 2 */ {0x21,0x41,0x45,0x4B,0x31}, /* 3 */
    {0x18,0x14,0x12,0x7F,0x10}, /* 4 */ {0x27,0x45,0x45,0x45,0x39}, /* 5 */
    {0x3C,0x4A,0x49,0x49,0x30}, /* 6 */ {0x01,0x71,0x09,0x05,0x03}, /* 7 */
    {0x36,0x49,0x49,0x49,0x36}, /* 8 */ {0x06,0x49,0x49,0x29,0x1E}, /* 9 */
    {0x00,0x36,0x36,0x00,0x00}, /* : */ {0x00,0x56,0x36,0x00,0x00}, /* ; */
    {0x08,0x14,0x22,0x41,0x00}, /* < */ {0x14,0x14,0x14,0x14,0x14}, /* = */
    {0x00,0x41,0x22,0x14,0x08}, /* > */ {0x02,0x01,0x51,0x09,0x06}, /* ? */
    {0x32,0x49,0x79,0x41,0x3E}, /* @ */ {0x7E,0x11,0x11,0x11,0x7E}, /* A */
    {0x7F,0x49,0x49,0x49,0x36}, /* B */ {0x3E,0x41,0x41,0x41,0x22}, /* C */
    {0x7F,0x41,0x41,0x22,0x1C}, /* D */ {0x7F,0x49,0x49,0x49,0x41}, /* E */
    {0x7F,0x09,0x09,0x09,0x01}, /* F */ {0x3E,0x41,0x49,0x49,0x7A}, /* G */
    {0x7F,0x08,0x08,0x08,0x7F}, /* H */ {0x00,0x41,0x7F,0x41,0x00}, /* I */
    {0x20,0x40,0x41,0x3F,0x01}, /* J */ {0x7F,0x08,0x14,0x22,0x41}, /* K */
    {0x7F,0x40,0x40,0x40,0x40}, /* L */ {0x7F,0x02,0x0C,0x02,0x7F}, /* M */
    {0x7F,0x04,0x08,0x10,0x7F}, /* N */ {0x3E,0x41,0x41,0x41,0x3E}, /* O */
    {0x7F,0x09,0x09,0x09,0x06}, /* P */ {0x3E,0x41,0x51,0x21,0x5E}, /* Q */
    {0x7F,0x09,0x19,0x29,0x46}, /* R */ {0x46,0x49,0x49,0x49,0x31}, /* S */
    {0x01,0x01,0x7F,0x01,0x01}, /* T */ {0x3F,0x40,0x40,0x40,0x3F}, /* U */
    {0x1F,0x20,0x40,0x20,0x1F}, /* V */ {0x3F,0x40,0x38,0x40,0x3F}, /* W */
    {0x63,0x14,0x08,0x14,0x63}, /* X */ {0x07,0x08,0x70,0x08,0x07}, /* Y */
    {0x61,0x51,0x49,0x45,0x43}, /* Z */ {0x00,0x7F,0x41,0x41,0x00}, /* [ */
    {0x02,0x04,0x08,0x10,0x20}, /* \ */ {0x00,0x41,0x41,0x7F,0x00}, /* ] */
    {0x04,0x02,0x01,0x02,0x04}, /* ^ */ {0x40,0x40,0x40,0x40,0x40}, /* _ */
    {0x00,0x01,0x02,0x04,0x00}, /* ` */ {0x20,0x54,0x54,0x54,0x78}, /* a */
    {0x7F,0x48,0x44,0x44,0x38}, /* b */ {0x38,0x44,0x44,0x44,0x20}, /* c */
    {0x38,0x44,0x44,0x48,0x7F}, /* d */ {0x38,0x54,0x54,0x54,0x18}, /* e */
    {0x08,0x7E,0x09,0x01,0x02}, /* f */ {0x0C,0x52,0x52,0x52,0x3E}, /* g */
    {0x7F,0x08,0x04,0x04,0x78}, /* h */ {0x00,0x44,0x7D,0x40,0x00}, /* i */
    {0x20,0x40,0x44,0x3D,0x00}, /* j */ {0x7F,0x10,0x28,0x44,0x00}, /* k */
    {0x00,0x41,0x7F,0x40,0x00}, /* l */ {0x7C,0x04,0x18,0x04,0x78}, /* m */
    {0x7C,0x08,0x04,0x04,0x78}, /* n */ {0x38,0x44,0x44,0x44,0x38}, /* o */
    {0x7C,0x14,0x14,0x14,0x08}, /* p */ {0x08,0x14,0x14,0x18,0x7C}, /* q */
    {0x7C,0x08,0x04,0x04,0x08}, /* r */ {0x48,0x54,0x54,0x54,0x20}, /* s */
    {0x04,0x3F,0x44,0x40,0x20}, /* t */ {0x3C,0x40,0x40,0x20,0x7C}, /* u */
    {0x1C,0x20,0x40,0x20,0x1C}, /* v */ {0x3C,0x40,0x30,0x40,0x3C}, /* w */
    {0x44,0x28,0x10,0x28,0x44}, /* x */ {0x0C,0x50,0x50,0x50,0x3C}, /* y */
    {0x44,0x64,0x54,0x4C,0x44}, /* z */ {0x00,0x08,0x36,0x41,0x00}, /* { */
    {0x00,0x00,0x7F,0x00,0x00}, /* | */ {0x00,0x41,0x36,0x08,0x00}, /* } */
    {0x10,0x08,0x08,0x10,0x08}, /* ~ */
};

sk_theme sk_theme_light(void)
{
    return (sk_theme){
        .bg = 255, .fg = 0, .muted = 102, .border = 0,
        .accent_bg = 0, .accent_fg = 255,
        .border_px = 2, .padding_px = 8, .scale_percent = 100
    };
}

sk_theme sk_theme_high_contrast(void)
{
    return (sk_theme){
        .bg = 255, .fg = 0, .muted = 0, .border = 0,
        .accent_bg = 0, .accent_fg = 255,
        .border_px = 3, .padding_px = 10, .scale_percent = 125
    };
}

sk_theme sk_theme_dark(void)
{
    return (sk_theme){
        .bg = 17, .fg = 238, .muted = 153, .border = 221,
        .accent_bg = 238, .accent_fg = 17,
        .border_px = 2, .padding_px = 8, .scale_percent = 100
    };
}

static sk_theme resolve_theme(const sk_theme *t)
{
    sk_theme res = t ? *t : sk_theme_light();
    if (res.scale_percent < 100) res.scale_percent = 100;
    if (res.scale_percent > 200) res.scale_percent = 200;
    return res;
}

int sk_rect_contains(sk_rect r, int32_t x, int32_t y)
{
    if (!r.width || !r.height || x < 0 || y < 0) return 0;
    return (uint32_t)x >= r.x && (uint32_t)x - r.x < r.width &&
           (uint32_t)y >= r.y && (uint32_t)y - r.y < r.height;
}

sk_rect sk_rect_inset(sk_rect r, uint32_t pad)
{
    if (pad > r.width / 2 || pad > r.height / 2)
        return (sk_rect){r.x + r.width / 2, r.y + r.height / 2, 0, 0};
    return (sk_rect){r.x + pad, r.y + pad, r.width - 2 * pad, r.height - 2 * pad};
}

void sk_rect_split_top(sk_rect r, uint32_t height, sk_rect *top, sk_rect *rest)
{
    uint32_t h = height < r.height ? height : r.height;
    if (top) *top = (sk_rect){r.x, r.y, r.width, h};
    if (rest) *rest = (sk_rect){r.x, r.y + h, r.width, r.height - h};
}

void sk_rect_split_bottom(sk_rect r, uint32_t height, sk_rect *rest, sk_rect *bottom)
{
    uint32_t h = height < r.height ? height : r.height;
    if (rest) *rest = (sk_rect){r.x, r.y, r.width, r.height - h};
    if (bottom) *bottom = (sk_rect){r.x, r.y + (r.height - h), r.width, h};
}

void sk_rect_split_left(sk_rect r, uint32_t width, sk_rect *left, sk_rect *rest)
{
    uint32_t w = width < r.width ? width : r.width;
    if (left) *left = (sk_rect){r.x, r.y, w, r.height};
    if (rest) *rest = (sk_rect){r.x + w, r.y, r.width - w, r.height};
}

void sk_rect_split_right(sk_rect r, uint32_t width, sk_rect *rest, sk_rect *right)
{
    uint32_t w = width < r.width ? width : r.width;
    if (rest) *rest = (sk_rect){r.x, r.y, r.width - w, r.height};
    if (right) *right = (sk_rect){r.x + (r.width - w), r.y, w, r.height};
}

void sk_focus_init(sk_focus *f, uint32_t count)
{
    if (!f) return;
    f->count = count;
    f->index = 0;
}

uint32_t sk_focus_next(sk_focus *f)
{
    if (!f || !f->count) return 0;
    f->index = (f->index + 1) % f->count;
    return f->index;
}

uint32_t sk_focus_prev(sk_focus *f)
{
    if (!f || !f->count) return 0;
    f->index = f->index ? f->index - 1 : f->count - 1;
    return f->index;
}

int sk_focus_set(sk_focus *f, uint32_t index)
{
    if (!f || index >= f->count) return SK_INVALID;
    f->index = index;
    return SK_OK;
}

int sk_ui_frame(sk_surface *s, const sk_theme *t, sk_rect r, uint8_t fill, uint32_t border_px)
{
    if (!s) return SK_INVALID;
    if (!r.width || !r.height) return SK_IDLE;
    sk_theme th = resolve_theme(t);
    int rc = sk_fill_diff(s, (int32_t)r.x, (int32_t)r.y, r.width, r.height, fill);
    if (rc < 0) return rc;
    int changed = rc == SK_OK;
    uint32_t b = border_px;
    if (b) {
        if (b > r.width / 2) b = r.width / 2;
        if (b > r.height / 2) b = r.height / 2;
        if (b) {
            rc = sk_fill_diff(s, (int32_t)r.x, (int32_t)r.y, r.width, b, th.border);
            if (rc < 0) return rc;
            changed |= rc == SK_OK;
            rc = sk_fill_diff(s, (int32_t)r.x, (int32_t)(r.y + r.height - b), r.width, b, th.border);
            if (rc < 0) return rc;
            changed |= rc == SK_OK;
            rc = sk_fill_diff(s, (int32_t)r.x, (int32_t)r.y, b, r.height, th.border);
            if (rc < 0) return rc;
            changed |= rc == SK_OK;
            rc = sk_fill_diff(s, (int32_t)(r.x + r.width - b), (int32_t)r.y, b, r.height, th.border);
            if (rc < 0) return rc;
            changed |= rc == SK_OK;
        }
    }
    return changed ? SK_OK : SK_IDLE;
}

int sk_ui_divider(sk_surface *s, const sk_theme *t, sk_rect r)
{
    if (!s) return SK_INVALID;
    if (!r.width || !r.height) return SK_IDLE;
    sk_theme th = resolve_theme(t);
    return sk_fill_diff(s, (int32_t)r.x, (int32_t)r.y, r.width, r.height, th.border);
}

static uint32_t pick_font_scale(const sk_theme *th, uint32_t box_h)
{
    uint32_t base = (th->scale_percent >= 175) ? 3u : (th->scale_percent >= 125) ? 2u : 1u;
    if (box_h >= 24 && base < 2) base = 2;
    while (base > 1 && base * 7u > box_h) --base;
    return base;
}

static int draw_bitmap_text(sk_surface *s, const sk_theme *th, sk_rect r,
                            const char *text, int align, uint8_t gray)
{
    if (!text || !*text || !r.width || !r.height) return SK_IDLE;
    uint32_t sc = pick_font_scale(th, r.height);
    uint32_t glyph_w = 5u * sc;
    uint32_t advance = 6u * sc;
    uint32_t glyph_h = 7u * sc;
    size_t len = strlen(text);
    uint32_t max_chars = (r.width + sc) / advance;
    if (!max_chars) return SK_IDLE;
    if (len > max_chars) len = max_chars;
    uint32_t total_w = (uint32_t)len * advance - sc;
    if (total_w > r.width) total_w = r.width;
    uint32_t start_x = r.x;
    if (align == SK_ALIGN_CENTER && r.width > total_w)
        start_x = r.x + (r.width - total_w) / 2;
    else if (align == SK_ALIGN_RIGHT && r.width > total_w)
        start_x = r.x + (r.width - total_w);
    uint32_t start_y = r.height > glyph_h ? r.y + (r.height - glyph_h) / 2 : r.y;

    int changed = 0;
    for (size_t i = 0; i < len; ++i) {
        unsigned ch = (unsigned char)text[i];
        if (ch < 32 || ch > 126) ch = '?';
        const uint8_t *cols = font5x7[ch - 32];
        uint32_t gx = start_x + (uint32_t)i * advance;
        if (gx + glyph_w > r.x + r.width) break;
        for (uint32_t cx = 0; cx < 5; ++cx) {
            uint8_t bits = cols[cx];
            for (uint32_t cy = 0; cy < 7; ++cy) {
                if (((unsigned)bits >> cy) & 1u) {
                    int rc = sk_fill_diff(s, (int32_t)(gx + cx * sc),
                                          (int32_t)(start_y + cy * sc), sc, sc, gray);
                    if (rc < 0) return rc;
                    changed |= rc == SK_OK;
                }
            }
        }
    }
    return changed ? SK_OK : SK_IDLE;
}

int sk_ui_label(sk_surface *s, const sk_theme *t, sk_rect r,
                const char *text, int align, uint8_t gray)
{
    if (!s || !text || align < SK_ALIGN_LEFT || align > SK_ALIGN_RIGHT) return SK_INVALID;
    sk_theme th = resolve_theme(t);
    if (th.text_cb) return th.text_cb(th.text_user, s, r, text, align, gray);
    return draw_bitmap_text(s, &th, r, text, align, gray);
}

int sk_ui_button(sk_surface *s, const sk_theme *t, sk_rect r,
                 const char *label, unsigned state)
{
    if (!s) return SK_INVALID;
    if (!r.width || !r.height) return SK_IDLE;
    sk_theme th = resolve_theme(t);
    uint8_t fill = th.bg;
    uint8_t text_gray = th.fg;
    uint32_t bpx = th.border_px ? th.border_px : 1;
    if (state & SK_UI_DISABLED) {
        text_gray = th.muted;
        bpx = 1;
    } else if (state & (SK_UI_PRESSED | SK_UI_CHECKED)) {
        fill = th.accent_bg;
        text_gray = th.accent_fg;
    }
    if (state & SK_UI_FOCUSED) bpx += 2;
    int rc = sk_ui_frame(s, &th, r, fill, bpx);
    if (rc < 0) return rc;
    int changed = rc == SK_OK;
    if (label && *label) {
        sk_rect inner = sk_rect_inset(r, bpx + 2);
        rc = sk_ui_label(s, &th, inner, label, SK_ALIGN_CENTER, text_gray);
        if (rc < 0) return rc;
        changed |= rc == SK_OK;
    }
    return changed ? SK_OK : SK_IDLE;
}

int sk_ui_image(sk_surface *s, const sk_theme *t, sk_rect r,
                const sk_gray8 *img, int degrees, unsigned raster_flags)
{
    if (!s || !img) return SK_INVALID;
    if (!r.width || !r.height) return SK_IDLE;
    sk_theme th = resolve_theme(t);
    sk_rect fit;
    int rc = sk_raster_fit(img, NULL, degrees, r.width, r.height, &fit);
    if (rc != SK_OK) return rc;
    rc = sk_fill_diff(s, (int32_t)r.x, (int32_t)r.y, r.width, r.height, th.bg);
    if (rc < 0) return rc;
    return sk_raster_draw(s, img, NULL, (int32_t)(r.x + fit.x), (int32_t)(r.y + fit.y),
                          fit.width, fit.height, degrees, raster_flags);
}

int sk_ui_slider_draw(sk_surface *s, const sk_theme *t, sk_rect r,
                      uint32_t value, uint32_t max, int focused)
{
    if (!s || !max || value > max) return SK_INVALID;
    if (!r.width || !r.height) return SK_IDLE;
    sk_theme th = resolve_theme(t);
    int rc = sk_ui_frame(s, &th, r, th.bg, focused ? th.border_px + 1 : 1);
    if (rc < 0) return rc;
    uint32_t track_h = r.height / 4;
    if (track_h < 4) track_h = r.height < 4 ? r.height : 4;
    uint32_t track_y = r.y + (r.height - track_h) / 2;
    uint32_t pad = r.width > 24 ? 12 : 2;
    uint32_t track_w = r.width > 2 * pad ? r.width - 2 * pad : r.width;
    uint32_t track_x = r.x + (r.width - track_w) / 2;
    sk_rect track = {track_x, track_y, track_w, track_h};
    rc = sk_fill_diff(s, (int32_t)track.x, (int32_t)track.y, track.width, track.height, th.muted);
    if (rc < 0) return rc;
    uint32_t filled = (uint32_t)((uint64_t)track_w * value / max);
    if (filled) {
        rc = sk_fill_diff(s, (int32_t)track.x, (int32_t)track.y, filled, track.height, th.fg);
        if (rc < 0) return rc;
    }
    uint32_t thumb_w = r.height > 12 ? 12 : (r.height / 2 ? r.height / 2 : 2);
    uint32_t thumb_h = r.height > 8 ? r.height - 6 : r.height;
    uint32_t tx = track_x + filled;
    if (tx + thumb_w / 2 > track_x + track_w) tx = track_x + track_w - thumb_w / 2;
    if (tx < track_x + thumb_w / 2) tx = track_x + thumb_w / 2;
    sk_rect thumb = {tx - thumb_w / 2, r.y + (r.height - thumb_h) / 2, thumb_w, thumb_h};
    return sk_ui_frame(s, &th, thumb, th.accent_bg, 1);
}

int sk_ui_slider_hit(sk_rect r, int32_t x, int32_t y, uint32_t max, uint32_t *out_value)
{
    if (!out_value || !max) return SK_INVALID;
    if (!sk_rect_contains(r, x, y)) return SK_IDLE;
    uint32_t pad = r.width > 24 ? 12 : 2;
    uint32_t track_w = r.width > 2 * pad ? r.width - 2 * pad : r.width;
    uint32_t track_x = r.x + (r.width - track_w) / 2;
    uint32_t ux = (uint32_t)x;
    if (ux <= track_x) {
        *out_value = 0;
    } else if (ux >= track_x + track_w) {
        *out_value = max;
    } else {
        *out_value = (uint32_t)(((uint64_t)(ux - track_x) * max + track_w / 2) / track_w);
    }
    return SK_OK;
}

static void dialog_layout(sk_rect area, int has_secondary,
                          sk_rect *box, sk_rect *title_r, sk_rect *body_r,
                          sk_rect *btn1, sk_rect *btn2)
{
    uint32_t w = area.width * 3 / 4;
    uint32_t h = area.height / 2;
    if (w < 120 && area.width >= 120) w = 120;
    if (h < 100 && area.height >= 100) h = 100;
    *box = (sk_rect){area.x + (area.width - w) / 2, area.y + (area.height - h) / 2, w, h};
    sk_rect inner = sk_rect_inset(*box, 12);
    sk_rect rest;
    uint32_t th = inner.height / 5;
    if (th < 20 && inner.height >= 20) th = 20;
    sk_rect_split_top(inner, th, title_r, &rest);
    uint32_t bh = inner.height / 4;
    if (bh < 28 && inner.height >= 28) bh = 28;
    sk_rect footer;
    sk_rect_split_bottom(rest, bh, body_r, &footer);
    if (has_secondary) {
        uint32_t gap = 10;
        uint32_t bw = footer.width > gap ? (footer.width - gap) / 2 : footer.width / 2;
        *btn2 = (sk_rect){footer.x, footer.y, bw, footer.height};
        *btn1 = (sk_rect){footer.x + footer.width - bw, footer.y, bw, footer.height};
    } else {
        *btn1 = footer;
        *btn2 = (sk_rect){0};
    }
}

int sk_ui_dialog_draw(sk_surface *s, const sk_theme *t, sk_rect area,
                      const char *title, const char *body,
                      const char *primary_btn, const char *secondary_btn,
                      int focused_btn)
{
    if (!s || !primary_btn) return SK_INVALID;
    if (!area.width || !area.height) return SK_IDLE;
    sk_theme th = resolve_theme(t);
    int has_sec = secondary_btn && *secondary_btn;
    sk_rect box, title_r, body_r, btn1, btn2;
    dialog_layout(area, has_sec, &box, &title_r, &body_r, &btn1, &btn2);
    int rc = sk_ui_frame(s, &th, box, th.bg, th.border_px + 1);
    if (rc < 0) return rc;
    if (title && *title) {
        rc = sk_ui_label(s, &th, title_r, title, SK_ALIGN_CENTER, th.fg);
        if (rc < 0) return rc;
    }
    sk_rect div = {title_r.x, title_r.y + title_r.height, title_r.width, 2};
    rc = sk_ui_divider(s, &th, div);
    if (rc < 0) return rc;
    if (body && *body) {
        rc = sk_ui_label(s, &th, sk_rect_inset(body_r, 6), body, SK_ALIGN_CENTER, th.fg);
        if (rc < 0) return rc;
    }
    if (has_sec) {
        rc = sk_ui_button(s, &th, btn2, secondary_btn, focused_btn == 2 ? SK_UI_FOCUSED : 0u);
        if (rc < 0) return rc;
    }
    return sk_ui_button(s, &th, btn1, primary_btn,
                        (focused_btn == 1 ? SK_UI_FOCUSED : 0u) | SK_UI_CHECKED);
}

int sk_ui_dialog_hit(sk_rect area, int has_secondary, int32_t x, int32_t y)
{
    if (!area.width || !area.height) return 0;
    sk_rect box, title_r, body_r, btn1, btn2;
    dialog_layout(area, has_secondary, &box, &title_r, &body_r, &btn1, &btn2);
    if (sk_rect_contains(btn1, x, y)) return 1;
    if (has_secondary && sk_rect_contains(btn2, x, y)) return 2;
    return 0;
}

int sk_ui_menu_draw(sk_surface *s, const sk_theme *t, const sk_grid *g,
                    const char *const *items, uint32_t selected)
{
    if (!s || !g || !items) return SK_INVALID;
    sk_theme th = resolve_theme(t);
    uint32_t first = 0, end = 0;
    int rc = sk_grid_range(g, &first, &end);
    if (rc != SK_OK) return rc;
    rc = sk_ui_frame(s, &th, g->viewport, th.bg, th.border_px);
    if (rc < 0) return rc;
    for (uint32_t i = first; i < end; ++i) {
        sk_rect cell;
        if (sk_grid_cell(g, i, &cell) != SK_OK) continue;
        int is_sel = i == selected;
        uint8_t bg = is_sel ? th.accent_bg : th.bg;
        uint8_t fg = is_sel ? th.accent_fg : th.fg;
        rc = sk_fill_diff(s, (int32_t)cell.x + 2, (int32_t)cell.y + 1,
                          cell.width > 4 ? cell.width - 4 : cell.width,
                          cell.height > 2 ? cell.height - 2 : cell.height, bg);
        if (rc < 0) return rc;
        if (items[i]) {
            rc = sk_ui_label(s, &th, sk_rect_inset(cell, 8), items[i], SK_ALIGN_LEFT, fg);
            if (rc < 0) return rc;
        }
        if (cell.height > 2) {
            sk_rect line = {cell.x + 4, cell.y + cell.height - 1,
                            cell.width > 8 ? cell.width - 8 : cell.width, 1};
            rc = sk_ui_divider(s, &th, line);
            if (rc < 0) return rc;
        }
    }
    return SK_OK;
}

int sk_ui_menu_hit(const sk_grid *g, int32_t x, int32_t y, uint32_t *index)
{
    return sk_grid_hit(g, x, y, index);
}

typedef struct kb_key {
    char ch;
    const char *label;
    uint8_t weight;
} kb_key;

static const kb_key kb_alpha_r0[] = {
    {'Q',"Q",1},{'W',"W",1},{'E',"E",1},{'R',"R",1},{'T',"T",1},
    {'Y',"Y",1},{'U',"U",1},{'I',"I",1},{'O',"O",1},{'P',"P",1}
};
static const kb_key kb_alpha_r1[] = {
    {'A',"A",1},{'S',"S",1},{'D',"D",1},{'F',"F",1},{'G',"G",1},
    {'H',"H",1},{'J',"J",1},{'K',"K",1},{'L',"L",1}
};
static const kb_key kb_alpha_r2[] = {
    {'\x0f',"123",2},{'Z',"Z",1},{'X',"X",1},{'C',"C",1},{'V',"V",1},
    {'B',"B",1},{'N',"N",1},{'M',"M",1},{'\b',"DEL",2}
};
static const kb_key kb_sym_r0[] = {
    {'1',"1",1},{'2',"2",1},{'3',"3",1},{'4',"4",1},{'5',"5",1},
    {'6',"6",1},{'7',"7",1},{'8',"8",1},{'9',"9",1},{'0',"0",1}
};
static const kb_key kb_sym_r1[] = {
    {'-',"-",1},{'/',"/",1},{':',":",1},{';',";",1},{'(',"(",1},
    {')',")",1},{'$',"$",1},{'&',"&",1},{'@',"@",1}
};
static const kb_key kb_sym_r2[] = {
    {'\x0f',"ABC",2},{'.',".",1},{',',",",1},{'?',"?",1},{'!',"!",1},
    {'\'',"'",1},{'_',"_",1},{'+',"+",1},{'\b',"DEL",2}
};
static const kb_key kb_r3[] = {
    {'\x0f',"SYM",2},{' ',"SPACE",5},{'.',".",1},{'\n',"OK",2}
};

static void kb_row(int symbols, int row, const kb_key **keys, size_t *count)
{
    if (row == 0) {
        *keys = symbols ? kb_sym_r0 : kb_alpha_r0;
        *count = 10;
    } else if (row == 1) {
        *keys = symbols ? kb_sym_r1 : kb_alpha_r1;
        *count = 9;
    } else if (row == 2) {
        *keys = symbols ? kb_sym_r2 : kb_alpha_r2;
        *count = 9;
    } else {
        *keys = kb_r3;
        *count = 4;
    }
}

static sk_rect kb_cell(sk_rect area, int row, size_t col, const kb_key *keys, size_t count)
{
    uint32_t total_w = 0;
    uint32_t before_w = 0;
    for (size_t i = 0; i < count; ++i) {
        if (i < col) before_w += keys[i].weight;
        total_w += keys[i].weight;
    }
    uint32_t y0 = area.y + (uint32_t)row * area.height / 4u;
    uint32_t y1 = area.y + (uint32_t)(row + 1) * area.height / 4u;
    uint32_t x0 = area.x + before_w * area.width / total_w;
    uint32_t x1 = area.x + (before_w + keys[col].weight) * area.width / total_w;
    return sk_rect_inset((sk_rect){x0, y0, x1 - x0, y1 - y0}, 2);
}

int sk_ui_keyboard_draw(sk_surface *s, const sk_theme *t, sk_rect area,
                        int symbols, int pressed_key)
{
    if (!s) return SK_INVALID;
    if (!area.width || !area.height) return SK_IDLE;
    sk_theme th = resolve_theme(t);
    int rc = sk_ui_frame(s, &th, area, th.bg, th.border_px);
    if (rc < 0) return rc;
    int idx = 0;
    for (int row = 0; row < 4; ++row) {
        const kb_key *keys = NULL;
        size_t count = 0;
        kb_row(symbols, row, &keys, &count);
        for (size_t col = 0; col < count; ++col, ++idx) {
            sk_rect r = kb_cell(area, row, col, keys, count);
            unsigned st = idx == pressed_key ? SK_UI_PRESSED : 0u;
            const char *lbl = (row == 3 && col == 0) ? (symbols ? "ABC" : "123") : keys[col].label;
            rc = sk_ui_button(s, &th, r, lbl, st);
            if (rc < 0) return rc;
        }
    }
    return SK_OK;
}

int sk_ui_keyboard_hit(sk_rect area, int symbols, int32_t x, int32_t y,
                       char *out_char, int *out_key_index)
{
    if (!out_char) return SK_INVALID;
    if (!sk_rect_contains(area, x, y)) return SK_IDLE;
    int idx = 0;
    for (int row = 0; row < 4; ++row) {
        const kb_key *keys = NULL;
        size_t count = 0;
        kb_row(symbols, row, &keys, &count);
        for (size_t col = 0; col < count; ++col, ++idx) {
            sk_rect r = kb_cell(area, row, col, keys, count);
            if (sk_rect_contains(r, x, y)) {
                *out_char = keys[col].ch;
                if (out_key_index) *out_key_index = idx;
                return SK_OK;
            }
        }
    }
    return SK_IDLE;
}
