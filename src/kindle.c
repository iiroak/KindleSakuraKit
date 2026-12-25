// SPDX-License-Identifier: GPL-3.0-only
#include "sakurakit_kindle.h"

#include <fbink.h>
#include <string.h>

/* FBInk itself has one global framebuffer mapping. */
struct sk_kindle {
    int fd;
    uint32_t width, height, pitch;
    uint8_t *map;
};
static sk_kindle panel = { .fd = -1 };

sk_kindle *sk_kindle_open(void)
{
    if (panel.fd >= 0) return NULL;
    int fd = fbink_open();
    if (fd < 0) return NULL;

    FBInkConfig cfg = { .is_quiet = true };
    FBInkState state = {0};
    if (fbink_init(fd, &cfg) != 0) goto fail;
    fbink_get_state(&cfg, &state);
    if (!state.is_mtk || strcmp(state.device_name, "PaperWhite 6") ||
        state.bpp != 8 || state.pixel_format != FBINK_PXFMT_Y8 ||
        state.inverted_grayscale || state.has_color_panel ||
        state.screen_width != 1272 || state.screen_height != 1696 ||
        state.scanline_stride < state.screen_width) goto fail;

    size_t bytes = 0;
    uint8_t *map = fbink_get_fb_pointer(fd, &bytes);
    if (!map || state.scanline_stride > bytes / state.screen_height) goto fail;
    panel = (sk_kindle){fd, state.screen_width, state.screen_height, state.scanline_stride, map};
    return &panel;

fail:
    fbink_close(fd);
    return NULL;
}

static int active(const sk_kindle *d) { return d == &panel && panel.fd >= 0; }

void sk_kindle_close(sk_kindle *d)
{
    if (!active(d)) return;
    fbink_close(d->fd);
    panel = (sk_kindle){ .fd = -1 };
}

uint32_t sk_kindle_width(const sk_kindle *d) { return active(d) ? d->width : 0; }
uint32_t sk_kindle_height(const sk_kindle *d) { return active(d) ? d->height : 0; }

static int submit(void *user, const uint8_t *pixels, uint32_t stride, const sk_rect *r, int mode)
{
    sk_kindle *d = user;
    FBInkConfig cfg = { .is_quiet = true, .is_flashing = mode == SK_CLEAN,
                        .wfm_mode = mode == SK_CLEAN ? WFM_GC16 :
                                    mode == SK_PAGE ? WFM_REAGL : WFM_AUTO };

    for (uint32_t y = r->y; y < r->y + r->height; ++y)
        memcpy(d->map + (size_t)y * d->pitch + r->x, pixels + (size_t)y * stride + r->x, r->width);

    /* The EPDC may discard a one-pixel-wide update. Expand only the request. */
    sk_rect a = *r;
    if (a.width == 1) {
        if (a.x + 1 == d->width) --a.x;
        a.width = 2;
    }
    if (a.height == 1) {
        if (a.y + 1 == d->height) --a.y;
        a.height = 2;
    }
    if (fbink_refresh(d->fd, a.y, a.x, a.width, a.height, &cfg) != 0) return -1;
    return fbink_wait_for_complete(d->fd, LAST_MARKER);
}

int sk_kindle_present(sk_kindle *d, sk_surface *s, int intent)
{
    if (!active(d) || sk_width(s) != d->width || sk_height(s) != d->height)
        return SK_INVALID;
    return sk_present(s, intent, submit, d);
}
