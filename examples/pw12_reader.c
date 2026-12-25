// SPDX-License-Identifier: GPL-3.0-only
#define _POSIX_C_SOURCE 200809L
/* Autonomous PW12 reader prototype combining FBInk, evdev touch, sysfs power,
 * LRU page cache, prefetch queue, raster scaler/dither, UI kit and progress bar. */
#include "sakurakit_kindle.h"
#include "sk_layout.h"
#include "sk_mem.h"
#include "sk_power.h"
#include "sk_prefetch.h"
#include "sk_raster.h"
#include "sk_touch.h"
#include "sk_ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { PAGE_W = 400, PAGE_H = 534, TOTAL_PAGES = 8, CACHE_SLOTS = 4 };

typedef struct reader_stats {
    uint32_t pages_shown;
    uint32_t gestures;
    uint32_t clean_refreshes;
    uint32_t page_refreshes;
    uint32_t ui_refreshes;
} reader_stats;

static uint64_t now_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000L);
}

static void free_page(void *user, void *value, size_t bytes)
{
    (void)user;
    (void)bytes;
    free(value);
}

static void fill_buf(uint8_t *buf, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint8_t g)
{
    if (x >= PAGE_W || y >= PAGE_H) return;
    if (w > PAGE_W - x) w = PAGE_W - x;
    if (h > PAGE_H - y) h = PAGE_H - y;
    for (uint32_t r = 0; r < h; ++r)
        memset(buf + (size_t)(y + r) * PAGE_W + x, g, w);
}

static void border_buf(uint8_t *buf, uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint32_t t)
{
    fill_buf(buf, x, y, w, t, 0);
    fill_buf(buf, x, y + h - t, w, t, 0);
    fill_buf(buf, x, y, t, h, 0);
    fill_buf(buf, x + w - t, y, t, h, 0);
}

static uint8_t *generate_page(uint32_t page)
{
    size_t n = (size_t)PAGE_W * PAGE_H;
    uint8_t *buf = malloc(n);
    if (!buf) return NULL;
    memset(buf, 255, n);
    /* Top halftone manga panel */
    for (uint32_t y = 20; y < 220; ++y) {
        for (uint32_t x = 18; x < 382; ++x) {
            unsigned tone = 140u + ((y + page * 17u) % 100u);
            if (((x + page) % 4u) == 0u && (y % 4u) == 0u) tone = 34u;
            buf[(size_t)y * PAGE_W + x] = (uint8_t)tone;
        }
    }
    border_buf(buf, 18, 20, 364, 200, 4);
    fill_buf(buf, 250, 38, 114, 110, 255);
    border_buf(buf, 250, 38, 114, 110, 3);
    for (uint32_t i = 0; i < 4; ++i)
        fill_buf(buf, 266, 56 + i * 20, 82 - ((i + page) & 1u) * 20, 5, 17);

    /* Bottom split panels varying by page index */
    uint32_t py = 238, ph = 276;
    uint32_t split = 150 + (page % 3u) * 40;
    fill_buf(buf, 18, py, split, ph, (uint8_t)(210 - (page % 4u) * 15));
    for (uint32_t y = py + 12; y < py + ph - 12; y += 8)
        fill_buf(buf, 28, y, split - 20, 2, (uint8_t)(34 + (page % 5u) * 17));
    border_buf(buf, 18, py, split, ph, 4);

    uint32_t rx = 18 + split + 18;
    uint32_t rw = 382 - rx;
    fill_buf(buf, rx, py, rw, ph, 240);
    int32_t cx = (int32_t)(rx + rw / 2);
    int32_t cy = (int32_t)(py + ph / 2);
    int32_t rad = 52 + (int32_t)(page % 3u) * 12;
    for (uint32_t y = py; y < py + ph; ++y) {
        for (uint32_t x = rx; x < rx + rw; ++x) {
            int32_t dx = (int32_t)x - cx;
            int32_t dy = (int32_t)y - cy;
            if (dx * dx + dy * dy < rad * rad)
                buf[(size_t)y * PAGE_W + x] = (uint8_t)(((x ^ y ^ page) & 4u) ? 51 : 17);
        }
    }
    border_buf(buf, rx, py, rw, ph, 4);
    return buf;
}

static uint8_t *get_or_load_page(sk_cache *cache, uint32_t page)
{
    uint8_t *buf = sk_cache_get(cache, page, NULL);
    if (buf) return buf;
    buf = generate_page(page);
    if (!buf) return NULL;
    if (sk_cache_put(cache, page, buf, (size_t)PAGE_W * PAGE_H) != SK_OK) {
        free(buf);
        return NULL;
    }
    return buf;
}

static void record_update(const sk_surface *s, reader_stats *st)
{
    sk_rect area;
    int mode = 0;
    if (sk_last_update(s, &area, &mode) != SK_OK) return;
    if (mode == SK_CLEAN) ++st->clean_refreshes;
    else if (mode == SK_PAGE) ++st->page_refreshes;
    else ++st->ui_refreshes;
}

static int draw_page(sk_surface *s, sk_cache *cache, sk_power *pw, uint32_t page)
{
    uint8_t *buf = get_or_load_page(cache, page);
    if (!buf) return SK_NOMEM;
    sk_theme th = sk_theme_light();
    th.scale_percent = 150;
    uint32_t w = sk_width(s), h = sk_height(s);
    sk_rect screen = {0, 0, w, h};
    sk_rect header, rest, body, footer;
    sk_rect_split_top(screen, 80, &header, &rest);
    sk_rect_split_bottom(rest, 76, &body, &footer);

    if (sk_fill(s, 0, 0, w, h, th.bg) != SK_OK) return SK_INVALID;

    /* Header: EXIT button + title + real battery/frontlight */
    sk_rect exit_btn = {16, 12, 160, 56};
    sk_ui_frame(s, &th, header, th.accent_bg, 0);
    sk_ui_button(s, &th, exit_btn, "EXIT", 0);

    sk_battery_info bat = {0};
    sk_frontlight fl = {0};
    if (pw) {
        (void)sk_power_battery(pw, &bat);
        (void)sk_power_frontlight_get(pw, &fl);
    }
    char status[64];
    snprintf(status, sizeof status, "SAKURAKIT  |  BAT %u%%  |  FL %u%%",
             (unsigned)bat.percent, (unsigned)fl.level);
    sk_ui_label(s, &th, (sk_rect){196, 12, w - 216, 56}, status, SK_ALIGN_RIGHT, th.accent_fg);

    /* Manga page */
    sk_gray8 img = {buf, (size_t)PAGE_W * PAGE_H, PAGE_W, PAGE_H, PAGE_W};
    sk_rect fit;
    if (sk_raster_fit(&img, NULL, 0, body.width - 32, body.height - 24, &fit) != SK_OK)
        return SK_INVALID;
    if (sk_raster_draw(s, &img, NULL,
                       (int32_t)(body.x + 16 + fit.x), (int32_t)(body.y + 12 + fit.y),
                       fit.width, fit.height, 0, SK_BILINEAR | SK_DITHER16) != SK_OK)
        return SK_INVALID;

    /* Footer: progress bar + page label */
    sk_ui_frame(s, &th, footer, th.bg, 2);
    char label[32];
    snprintf(label, sizeof label, "PAGE %u / %u", (unsigned)(page + 1), (unsigned)TOTAL_PAGES);
    sk_ui_label(s, &th, (sk_rect){24, footer.y + 10, 260, 56}, label, SK_ALIGN_LEFT, th.fg);
    sk_rect bar = {300, footer.y + 26, w - 332, 24};
    sk_fill(s, (int32_t)bar.x, (int32_t)bar.y, bar.width, bar.height, th.muted);
    sk_progress(s, bar, 0, page + 1, TOTAL_PAGES, th.fg, th.muted);
    return SK_OK;
}

int main(int argc, char **argv)
{
    int run = 0;
    uint32_t max_seconds = 15;
    uint32_t max_events = 0;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--run")) {
            run = 1;
        } else if (!strcmp(argv[i], "--max-seconds") && i + 1 < argc) {
            max_seconds = (uint32_t)strtoul(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--max-events") && i + 1 < argc) {
            max_events = (uint32_t)strtoul(argv[++i], NULL, 10);
        } else {
            fputs("sk-pw12-reader --run [--max-seconds N] [--max-events N]\n", stderr);
            return 2;
        }
    }
    if (!run) {
        fputs("Pass --run to open the physical PW12 display and touch device.\n", stderr);
        return 2;
    }

    int ok = 0;
    sk_kindle *dev = sk_kindle_open();
    sk_touch *touch = dev ? sk_touch_open(NULL, sk_kindle_width(dev), sk_kindle_height(dev)) : NULL;
    sk_input *inp = sk_input_create(NULL);
    sk_power *pw = sk_power_create_sysfs(NULL, NULL);
    sk_surface *s = dev ? sk_create(sk_kindle_width(dev), sk_kindle_height(dev), 6) : NULL;
    sk_cache *cache = sk_cache_create((size_t)PAGE_W * PAGE_H * CACHE_SLOTS, CACHE_SLOTS, free_page, NULL);
    sk_prefetch *pf = sk_prefetch_create(8);
    reader_stats st = {0};
    uint32_t page = 0;

    if (!dev || !touch || !inp || !s || !cache || !pf) goto done;

    if (draw_page(s, cache, pw, page) != SK_OK) goto done;
    if (sk_kindle_present(dev, s, SK_PAGE) != SK_OK) goto done;
    record_update(s, &st);
    ++st.pages_shown;

    /* Prefetch next page immediately into LRU cache */
    sk_prefetch_plan(pf, page, TOTAL_PAGES, 1);
    uint64_t jid = 0;
    uint32_t pf_page = 0;
    if (sk_prefetch_next(pf, &jid, &pf_page) == SK_OK)
        (void)get_or_load_page(cache, pf_page);

    uint64_t t0 = now_ms();
    uint64_t deadline = max_seconds ? t0 + (uint64_t)max_seconds * 1000u : UINT64_MAX;
    uint32_t w = sk_kindle_width(dev);

    while (now_ms() < deadline) {
        if (max_events && st.gestures >= max_events) break;
        uint64_t cur = now_ms();
        uint32_t rem = deadline == UINT64_MAX ? 1000u : (cur >= deadline ? 0u : (uint32_t)(deadline - cur));
        sk_gesture g = {0};
        int rc = sk_touch_poll(touch, inp, rem, &g);
        if (rc < 0) break;
        if (rc == SK_IDLE) continue;

        int intent = -1;
        int exit_req = 0;
        if (g.type == SK_GESTURE_TAP) {
            ++st.gestures;
            if (g.x < 180 && g.y < 100) {
                exit_req = 1;
            } else if ((uint32_t)g.x < w / 2u) {
                if (page > 0) --page;
                intent = SK_PAGE;
            } else {
                if (page + 1 < TOTAL_PAGES) ++page;
                intent = SK_PAGE;
            }
        } else if (g.type == SK_GESTURE_SWIPE) {
            ++st.gestures;
            if (g.dx < 0 && page + 1 < TOTAL_PAGES) {
                ++page;
                intent = SK_PAGE;
            } else if (g.dx > 0 && page > 0) {
                --page;
                intent = SK_PAGE;
            }
        } else if (g.type == SK_GESTURE_HOLD) {
            ++st.gestures;
            intent = SK_CLEAN;
        }

        if (exit_req) break;
        if (intent == SK_PAGE) {
            if (draw_page(s, cache, pw, page) != SK_OK) goto done;
            if (sk_kindle_present(dev, s, SK_PAGE) != SK_OK) goto done;
            record_update(s, &st);
            ++st.pages_shown;
            sk_prefetch_plan(pf, page, TOTAL_PAGES, 1);
            if (sk_prefetch_next(pf, &jid, &pf_page) == SK_OK)
                (void)get_or_load_page(cache, pf_page);
        } else if (intent == SK_CLEAN) {
            if (sk_kindle_present(dev, s, SK_CLEAN) != SK_OK) goto done;
            record_update(s, &st);
        }
    }
    ok = 1;

done:
    if (cache) {
        sk_cache_stats cs = {0};
        (void)sk_cache_stats_get(cache, &cs);
        printf("{\"ok\":%s,\"pages_shown\":%u,\"final_page\":%u,\"gestures\":%u,"
               "\"cache_hits\":%llu,\"cache_misses\":%llu,\"cache_evictions\":%llu,"
               "\"clean_refreshes\":%u,\"page_refreshes\":%u,\"ui_refreshes\":%u}\n",
               ok ? "true" : "false", st.pages_shown, page + 1, st.gestures,
               (unsigned long long)cs.hits, (unsigned long long)cs.misses,
               (unsigned long long)cs.evictions,
               st.clean_refreshes, st.page_refreshes, st.ui_refreshes);
        fflush(stdout);
    }
    sk_prefetch_destroy(pf);
    sk_cache_destroy(cache);
    sk_destroy(s);
    sk_power_destroy(pw);
    sk_input_destroy(inp);
    sk_touch_close(touch);
    sk_kindle_close(dev);
    return ok ? 0 : 1;
}
