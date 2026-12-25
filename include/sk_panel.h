// SPDX-License-Identifier: GPL-3.0-only
#ifndef SK_PANEL_H
#define SK_PANEL_H
#include "sakurakit.h"
#ifdef __cplusplus
extern "C" {
#endif

/* Headless display. Percent of the prior gray retained on non-clean updates.
 * This is a visual aid, not a timing or electro-optical model. */
typedef struct sk_panel sk_panel;
sk_panel *sk_panel_create(uint32_t width, uint32_t height, uint32_t ghost_percent);
void sk_panel_destroy(sk_panel *panel);
int sk_panel_set_ghosting(sk_panel *panel, uint32_t percent);
int sk_panel_present(sk_panel *panel, sk_surface *surface, int intent);
const uint8_t *sk_panel_pixels(const sk_panel *panel);
/* Last successful update. Returns SK_IDLE before the first submission. */
int sk_panel_last(const sk_panel *panel, sk_rect *area, int *mode);
/* Binary PGM (P5), including any simulated residue. */
int sk_panel_save(const sk_panel *panel, const char *path);

#ifdef __cplusplus
}
#endif
#endif
