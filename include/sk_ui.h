// SPDX-License-Identifier: GPL-3.0-only
#ifndef SK_UI_H
#define SK_UI_H

#include "sk_layout.h"
#include "sk_raster.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    SK_ALIGN_LEFT = 0,
    SK_ALIGN_CENTER = 1,
    SK_ALIGN_RIGHT = 2
};

enum {
    SK_UI_FOCUSED = 1u,
    SK_UI_PRESSED = 2u,
    SK_UI_DISABLED = 4u,
    SK_UI_CHECKED = 8u
};

/* Optional external text renderer callback (e.g. backed by sk_text). */
typedef int (*sk_ui_text_fn)(void *user, sk_surface *s, sk_rect bounds,
                             const char *text, int align, uint8_t gray);

typedef struct sk_theme {
    uint8_t bg;
    uint8_t fg;
    uint8_t muted;
    uint8_t border;
    uint8_t accent_bg;
    uint8_t accent_fg;
    uint32_t border_px;
    uint32_t padding_px;
    uint32_t scale_percent; /* 100..200 */
    sk_ui_text_fn text_cb;
    void *text_user;
} sk_theme;

sk_theme sk_theme_light(void);
sk_theme sk_theme_high_contrast(void);
sk_theme sk_theme_dark(void);

/* Adaptive layout helpers. */
int sk_rect_contains(sk_rect r, int32_t x, int32_t y);
sk_rect sk_rect_inset(sk_rect r, uint32_t pad);
void sk_rect_split_top(sk_rect r, uint32_t height, sk_rect *top, sk_rect *rest);
void sk_rect_split_bottom(sk_rect r, uint32_t height, sk_rect *rest, sk_rect *bottom);
void sk_rect_split_left(sk_rect r, uint32_t width, sk_rect *left, sk_rect *rest);
void sk_rect_split_right(sk_rect r, uint32_t width, sk_rect *rest, sk_rect *right);

/* Focus ring navigation. */
typedef struct sk_focus {
    uint32_t count;
    uint32_t index;
} sk_focus;

void sk_focus_init(sk_focus *f, uint32_t count);
uint32_t sk_focus_next(sk_focus *f);
uint32_t sk_focus_prev(sk_focus *f);
int sk_focus_set(sk_focus *f, uint32_t index);

/* Zero-heap E-Ink widgets. theme == NULL selects sk_theme_light(). */
int sk_ui_frame(sk_surface *s, const sk_theme *t, sk_rect r, uint8_t fill, uint32_t border_px);
int sk_ui_divider(sk_surface *s, const sk_theme *t, sk_rect r);
int sk_ui_label(sk_surface *s, const sk_theme *t, sk_rect r,
                const char *text, int align, uint8_t gray);
int sk_ui_button(sk_surface *s, const sk_theme *t, sk_rect r,
                 const char *label, unsigned state);
int sk_ui_image(sk_surface *s, const sk_theme *t, sk_rect r,
                const sk_gray8 *img, int degrees, unsigned raster_flags);

int sk_ui_slider_draw(sk_surface *s, const sk_theme *t, sk_rect r,
                      uint32_t value, uint32_t max, int focused);
int sk_ui_slider_hit(sk_rect r, int32_t x, int32_t y, uint32_t max, uint32_t *out_value);

int sk_ui_dialog_draw(sk_surface *s, const sk_theme *t, sk_rect area,
                      const char *title, const char *body,
                      const char *primary_btn, const char *secondary_btn,
                      int focused_btn);
/* Returns 1 for primary button, 2 for secondary button, 0 outside buttons, < 0 on error. */
int sk_ui_dialog_hit(sk_rect area, int has_secondary, int32_t x, int32_t y);

int sk_ui_menu_draw(sk_surface *s, const sk_theme *t, const sk_grid *g,
                    const char *const *items, uint32_t selected);
int sk_ui_menu_hit(const sk_grid *g, int32_t x, int32_t y, uint32_t *index);

/* On-screen keyboard (layer 0 = QWERTY, layer 1 = digits/symbols).
 * Special characters: '\b' backspace, '\n' enter, ' ' space, '\x0f' layer toggle. */
int sk_ui_keyboard_draw(sk_surface *s, const sk_theme *t, sk_rect area,
                        int symbols, int pressed_key);
int sk_ui_keyboard_hit(sk_rect area, int symbols, int32_t x, int32_t y,
                       char *out_char, int *out_key_index);

#ifdef __cplusplus
}
#endif
#endif
