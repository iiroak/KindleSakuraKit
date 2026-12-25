// SPDX-License-Identifier: GPL-3.0-only
#include "sakurakit_kindle.h"
#include <fbink.h>
#undef NDEBUG
#include <assert.h>
#include <string.h>

enum { WIDTH = 1272, HEIGHT = 1696, PITCH = 1280 };
static uint8_t memory[PITCH * HEIGHT];
static size_t available = sizeof memory;
static FBInkState info = {.screen_width = WIDTH, .screen_height = HEIGHT, .bpp = 8,
    .pixel_format = FBINK_PXFMT_Y8, .scanline_stride = PITCH, .device_name = "PaperWhite 6", .is_mtk = true};
static FBInkConfig last;
static sk_rect region;
static int opened, fail_refresh, fail_wait, waits;

/* Match the pinned FBInk headers but never open a real framebuffer. */
int fbink_open(void) { assert(!opened); opened = 1; return 12; }
int fbink_init(int fd, const FBInkConfig *cfg) { assert(fd == 12 && cfg->is_quiet); return 0; }
int fbink_close(int fd) { assert(fd == 12 && opened); opened = 0; return 0; }
void fbink_get_state(const FBInkConfig *cfg, FBInkState *state) { (void)cfg; *state = info; }
unsigned char *fbink_get_fb_pointer(int fd, size_t *size)
{
    assert(fd == 12);
    *size = available;
    return memory;
}
int fbink_refresh(int fd, uint32_t y, uint32_t x, uint32_t w, uint32_t h, const FBInkConfig *cfg)
{
    assert(fd == 12);
    region = (sk_rect){x,y,w,h};
    last = *cfg;
    return fail_refresh;
}
int fbink_wait_for_complete(int fd, uint32_t marker)
{
    assert(fd == 12 && marker == LAST_MARKER);
    waits++;
    return fail_wait;
}

int main(void)
{
    info.bpp = 32;
    assert(!sk_kindle_open() && !opened);
    info.bpp = 8;
    info.inverted_grayscale = true;
    assert(!sk_kindle_open() && !opened);
    info.inverted_grayscale = false;
    info.is_mtk = false;
    assert(!sk_kindle_open() && !opened);
    info.is_mtk = true;
    available--;
    assert(!sk_kindle_open() && !opened);
    available++;
    sk_kindle *d = sk_kindle_open();
    assert(d && !sk_kindle_open());
    assert(sk_kindle_width(d) == WIDTH && sk_kindle_height(d) == HEIGHT);
    sk_surface *s = sk_create(WIDTH, HEIGHT, 6);
    assert(sk_kindle_present(d, NULL, SK_UI) == SK_INVALID);
    assert(sk_kindle_present(d, s, SK_PAGE) == SK_OK);
    assert(last.is_flashing && last.wfm_mode == WFM_GC16 && waits == 1);
    assert(region.width == WIDTH && region.height == HEIGHT);
    for (int y = 0; y < HEIGHT; ++y) {
        assert(memory[y * PITCH + WIDTH - 1] == 255);
        assert(memory[y * PITCH + WIDTH] == 0);
    }
    assert(sk_fill(s, WIDTH-1, HEIGHT-1, 1, 1, 23) == SK_OK);
    fail_refresh = -1;
    assert(sk_kindle_present(d, s, SK_UI) == SK_BACKEND && waits == 1);
    fail_refresh = 0;
    fail_wait = -1;
    assert(sk_kindle_present(d, s, SK_UI) == SK_BACKEND && waits == 2);
    fail_wait = 0;
    assert(sk_kindle_present(d, s, SK_UI) == SK_OK && waits == 3);
    assert(region.x == WIDTH-2 && region.y == HEIGHT-2 && region.width == 2 && region.height == 2);
    assert(memory[(HEIGHT-1)*PITCH + WIDTH-1] == 23);
    assert(!last.is_flashing && last.wfm_mode == WFM_AUTO);
    assert(sk_fill(s, 0, 0, WIDTH, HEIGHT, 150) == SK_OK);
    assert(sk_kindle_present(d, s, SK_PAGE) == SK_OK);
    assert(!last.is_flashing && last.wfm_mode == WFM_REAGL);
    assert(sk_kindle_present(d, s, SK_PAGE) == SK_IDLE && waits == 4);
    sk_kindle_close(d);
    assert(!opened && sk_kindle_present(d, s, SK_CLEAN) == SK_INVALID);
    sk_destroy(s);
    return 0;
}
