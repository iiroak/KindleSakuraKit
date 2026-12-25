// SPDX-License-Identifier: GPL-3.0-only
#define _POSIX_C_SOURCE 200809L
/* Physical PW12 idle CPU, sysfs frontlight suspend/resume, and prolonged soak validator. */
#include "sakurakit_kindle.h"
#include "sk_layout.h"
#include "sk_loop.h"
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
#include <unistd.h>

enum { PAGE_W = 400, PAGE_H = 534, CACHE_SLOTS = 4 };

typedef struct heartbeat_ctx {
    uint32_t count;
} heartbeat_ctx;

static void on_heartbeat(void *user, uint64_t now_ms)
{
    (void)now_ms;
    heartbeat_ctx *ctx = user;
    ++ctx->count;
}

static uint64_t clock_ns(clockid_t id)
{
    struct timespec ts;
    if (clock_gettime(id, &ts) != 0) return 0;
    return (uint64_t)ts.tv_sec * 1000000000u + (uint64_t)ts.tv_nsec;
}

static uint64_t now_ms(void)
{
    return clock_ns(CLOCK_MONOTONIC) / 1000000u;
}

static unsigned long current_rss_kib(void)
{
    FILE *f = fopen("/proc/self/statm", "r");
    if (!f) return 0;
    unsigned long size = 0, resident = 0;
    int ok = fscanf(f, "%lu %lu", &size, &resident) == 2;
    fclose(f);
    if (!ok) return 0;
    long page = sysconf(_SC_PAGESIZE);
    if (page <= 0) return 0;
    return (unsigned long)(((uint64_t)resident * (uint64_t)page) / 1024u);
}

static long read_sysfs_long(const char *path)
{
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    long v = 0;
    (void)fscanf(f, "%ld", &v);
    fclose(f);
    return v;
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
    for (uint32_t y = 20; y < 220; ++y) {
        for (uint32_t x = 18; x < 382; ++x) {
            unsigned tone = 140u + ((y + page * 19u) % 100u);
            if (((x + page) % 4u) == 0u && (y % 4u) == 0u) tone = 34u;
            buf[(size_t)y * PAGE_W + x] = (uint8_t)tone;
        }
    }
    border_buf(buf, 18, 20, 364, 200, 4);
    fill_buf(buf, 250, 38, 114, 110, 255);
    border_buf(buf, 250, 38, 114, 110, 3);
    for (uint32_t i = 0; i < 4; ++i)
        fill_buf(buf, 266, 56 + i * 20, 82 - ((i + page) & 1u) * 20, 5, 17);
    uint32_t py = 238, ph = 276;
    uint32_t split = 140 + (page % 4u) * 32;
    fill_buf(buf, 18, py, split, ph, (uint8_t)(220 - (page % 4u) * 17));
    border_buf(buf, 18, py, split, ph, 4);
    uint32_t rx = 18 + split + 18;
    uint32_t rw = 382 - rx;
    fill_buf(buf, rx, py, rw, ph, 238);
    int32_t cx = (int32_t)(rx + rw / 2);
    int32_t cy = (int32_t)(py + ph / 2);
    int32_t rad = 44 + (int32_t)(page % 4u) * 10;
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

static int draw_soak_page(sk_surface *s, sk_cache *cache, sk_power *pw, uint32_t page, uint32_t total)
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

    sk_ui_frame(s, &th, header, th.accent_bg, 0);
    sk_battery_info bat = {0};
    sk_thermal_info thm = {0};
    if (pw) {
        (void)sk_power_battery(pw, &bat);
        (void)sk_power_thermal(pw, &thm);
    }
    char status[64];
    snprintf(status, sizeof status, "SOAK  |  BAT %u%%  |  %ldC",
             (unsigned)bat.percent, (long)(thm.panel_millic / 1000));
    sk_ui_label(s, &th, (sk_rect){24, 12, w - 48, 56}, status, SK_ALIGN_CENTER, th.accent_fg);

    sk_gray8 img = {buf, (size_t)PAGE_W * PAGE_H, PAGE_W, PAGE_H, PAGE_W};
    sk_rect fit;
    if (sk_raster_fit(&img, NULL, 0, body.width - 32, body.height - 24, &fit) != SK_OK)
        return SK_INVALID;
    if (sk_raster_draw(s, &img, NULL,
                       (int32_t)(body.x + 16 + fit.x), (int32_t)(body.y + 12 + fit.y),
                       fit.width, fit.height, 0, SK_BILINEAR | SK_DITHER16) != SK_OK)
        return SK_INVALID;

    sk_ui_frame(s, &th, footer, th.bg, 2);
    char label[32];
    snprintf(label, sizeof label, "PAGE %u / %u", (unsigned)(page + 1), (unsigned)total);
    sk_ui_label(s, &th, (sk_rect){24, footer.y + 10, 280, 56}, label, SK_ALIGN_LEFT, th.fg);
    sk_rect bar = {320, footer.y + 26, w - 352, 24};
    sk_fill(s, (int32_t)bar.x, (int32_t)bar.y, bar.width, bar.height, th.muted);
    sk_progress(s, bar, 0, page + 1, total, th.fg, th.muted);
    return SK_OK;
}

static int parse_u32(const char *s, uint32_t *out)
{
    if (!*s || strspn(s, "0123456789") != strlen(s)) return 0;
    *out = (uint32_t)strtoul(s, NULL, 10);
    return 1;
}

int main(int argc, char **argv)
{
    int run = 0, test_suspend = 0;
    uint32_t idle_seconds = 20, soak_pages = 24;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--run")) {
            run = 1;
        } else if (!strcmp(argv[i], "--test-suspend")) {
            test_suspend = 1;
        } else if (!strcmp(argv[i], "--idle-seconds") && i + 1 < argc) {
            if (!parse_u32(argv[++i], &idle_seconds) || idle_seconds > 600) return 2;
        } else if (!strcmp(argv[i], "--soak-pages") && i + 1 < argc) {
            if (!parse_u32(argv[++i], &soak_pages) || soak_pages > 240) return 2;
        } else {
            fputs("sk-pw12-soak --run [--idle-seconds N] [--test-suspend] [--soak-pages N]\n", stderr);
            return 2;
        }
    }
    if (!run) {
        fputs("Pass --run to run idle, frontlight suspend/resume, and soak tests on PW12.\n", stderr);
        return 2;
    }

    int ok = 0;
    unsigned long rss_start = current_rss_kib();
    sk_kindle *dev = sk_kindle_open();
    sk_touch *touch = dev ? sk_touch_open(NULL, sk_kindle_width(dev), sk_kindle_height(dev)) : NULL;
    sk_input *inp = sk_input_create(NULL);
    sk_power *pw = sk_power_create_sysfs(NULL, NULL);
    sk_loop *loop = sk_loop_create(8, 8);
    sk_surface *s = dev ? sk_create(sk_kindle_width(dev), sk_kindle_height(dev), 6) : NULL;
    sk_cache *cache = sk_cache_create((size_t)PAGE_W * PAGE_H * CACHE_SLOTS, CACHE_SLOTS, free_page, NULL);
    sk_prefetch *pf = sk_prefetch_create(8);
    if (!dev || !touch || !inp || !pw || !loop || !s || !cache || !pf) goto done;

    /* 1. Zero-polling idle measurement */
    sk_battery_info bat0 = {0}, bat1 = {0};
    sk_thermal_info thm0 = {0}, thm1 = {0};
    (void)sk_power_battery(pw, &bat0);
    (void)sk_power_thermal(pw, &thm0);
    long volt0 = read_sysfs_long("/sys/class/power_supply/bd71827_bat/voltage_now");
    long curr0 = read_sysfs_long("/sys/class/power_supply/bd71827_bat/current_now");

    heartbeat_ctx hb = {0};
    uint64_t idle_t0 = now_ms();
    uint64_t idle_w0 = clock_ns(CLOCK_MONOTONIC);
    uint64_t idle_c0 = clock_ns(CLOCK_PROCESS_CPUTIME_ID);
    if (idle_seconds > 0) {
        (void)sk_loop_timer_add(loop, idle_t0, 2000u, 2000u, on_heartbeat, &hb);
        uint64_t deadline = idle_t0 + (uint64_t)idle_seconds * 1000u;
        for (;;) {
            uint64_t cur = now_ms();
            if (cur >= deadline) break;
            uint32_t rem = (uint32_t)(deadline - cur);
            uint32_t wait = sk_loop_timeout(loop, inp, cur);
            if (wait > rem) wait = rem;
            sk_gesture g = {0};
            int rc = sk_touch_poll(touch, inp, wait, &g);
            if (rc < 0) goto done;
            (void)sk_loop_step(loop, now_ms());
        }
    }
    uint64_t idle_w1 = clock_ns(CLOCK_MONOTONIC);
    uint64_t idle_c1 = clock_ns(CLOCK_PROCESS_CPUTIME_ID);
    unsigned long rss_after_idle = current_rss_kib();
    double idle_wall_ms = (double)(idle_w1 - idle_w0) / 1000000.0;
    double idle_cpu_ms = (double)(idle_c1 - idle_c0) / 1000000.0;
    double idle_cpu_pct = idle_wall_ms > 0.0 ? (idle_cpu_ms * 100.0 / idle_wall_ms) : 0.0;

    (void)sk_power_battery(pw, &bat1);
    (void)sk_power_thermal(pw, &thm1);
    long volt1 = read_sysfs_long("/sys/class/power_supply/bd71827_bat/voltage_now");
    long curr1 = read_sysfs_long("/sys/class/power_supply/bd71827_bat/current_now");

    /* 2. Physical sysfs frontlight suspend/resume */
    int suspend_ok = 1;
    int suspend_idem = 0, resume_idem = 0;
    sk_frontlight orig_fl = {0}, sus_fl = {0}, res_fl = {0};
    if (test_suspend) {
        suspend_ok = 0;
        if (sk_power_frontlight_get(pw, &orig_fl) == SK_OK &&
            sk_power_suspend(pw) == SK_OK) {
            suspend_idem = (sk_power_suspend(pw) == SK_IDLE);
            int st_sus = sk_power_state(pw);
            int got_sus = (sk_power_frontlight_get(pw, &sus_fl) == SK_OK);
            struct timespec nap = {0, 500000000L};
            nanosleep(&nap, NULL);
            int res_rc = sk_power_resume(pw);
            resume_idem = (sk_power_resume(pw) == SK_IDLE);
            int st_res = sk_power_state(pw);
            int got_res = (sk_power_frontlight_get(pw, &res_fl) == SK_OK);
            int dl = (int)res_fl.level - (int)orig_fl.level;
            int dw = (int)res_fl.warmth - (int)orig_fl.warmth;
            if (dl < 0) dl = -dl;
            if (dw < 0) dw = -dw;
            suspend_ok = (res_rc == SK_OK && st_sus == SK_POWER_SUSPENDED &&
                          st_res == SK_POWER_ACTIVE && got_sus && got_res &&
                          sus_fl.level == 0 && sus_fl.warmth == 0 &&
                          suspend_idem && resume_idem && dl <= 1 && dw <= 1);
        }
    }

    /* 3. Prolonged E-Ink soak & leak check */
    unsigned long rss_before_soak = current_rss_kib();
    uint32_t pages_shown = 0, clean_refreshes = 0, page_refreshes = 0, ui_refreshes = 0;
    uint64_t soak_w0 = clock_ns(CLOCK_MONOTONIC);
    uint64_t soak_c0 = clock_ns(CLOCK_PROCESS_CPUTIME_ID);
    for (uint32_t p = 0; p < soak_pages; ++p) {
        if (draw_soak_page(s, cache, pw, p, soak_pages) != SK_OK) goto done;
        if (sk_kindle_present(dev, s, SK_PAGE) != SK_OK) goto done;
        sk_rect area;
        int mode = 0;
        if (sk_last_update(s, &area, &mode) == SK_OK) {
            if (mode == SK_CLEAN) ++clean_refreshes;
            else if (mode == SK_PAGE) ++page_refreshes;
            else ++ui_refreshes;
        }
        ++pages_shown;
        sk_prefetch_plan(pf, p, soak_pages, 1);
        uint64_t jid = 0;
        uint32_t pf_page = 0;
        if (sk_prefetch_next(pf, &jid, &pf_page) == SK_OK)
            (void)get_or_load_page(cache, pf_page);
    }
    uint64_t soak_w1 = clock_ns(CLOCK_MONOTONIC);
    uint64_t soak_c1 = clock_ns(CLOCK_PROCESS_CPUTIME_ID);
    unsigned long rss_after_soak = current_rss_kib();
    double soak_wall_ms = (double)(soak_w1 - soak_w0) / 1000000.0;
    double soak_cpu_ms = (double)(soak_c1 - soak_c0) / 1000000.0;
    double soak_cpu_pct = soak_wall_ms > 0.0 ? (soak_cpu_ms * 100.0 / soak_wall_ms) : 0.0;
    long rss_delta = (long)rss_after_soak - (long)rss_before_soak;

    sk_cache_stats cs = {0};
    (void)sk_cache_stats_get(cache, &cs);

    ok = (!test_suspend || suspend_ok) && pages_shown == soak_pages;
    printf("{\"ok\":%s,\"rss_start_kib\":%lu,\"rss_after_idle_kib\":%lu,"
           "\"idle\":{\"wall_ms\":%.2f,\"cpu_ms\":%.2f,\"cpu_pct\":%.3f,\"heartbeats\":%u,"
           "\"bat_start\":{\"pct\":%u,\"volt_uv\":%ld,\"curr_ua\":%ld,\"panel_mc\":%d,\"bat_mc\":%d},"
           "\"bat_end\":{\"pct\":%u,\"volt_uv\":%ld,\"curr_ua\":%ld,\"panel_mc\":%d,\"bat_mc\":%d}},"
           "\"suspend\":{\"tested\":%s,\"ok\":%s,\"orig_fl\":[%u,%u],\"suspended_fl\":[%u,%u],"
           "\"resumed_fl\":[%u,%u],\"suspend_idem\":%s,\"resume_idem\":%s},"
           "\"soak\":{\"pages_shown\":%u,\"wall_ms\":%.2f,\"cpu_ms\":%.2f,\"cpu_pct\":%.2f,"
           "\"clean_refreshes\":%u,\"page_refreshes\":%u,\"ui_refreshes\":%u,"
           "\"cache_hits\":%llu,\"cache_misses\":%llu,\"cache_evictions\":%llu,"
           "\"rss_before_kib\":%lu,\"rss_after_kib\":%lu,\"rss_delta_kib\":%ld}}\n",
           ok ? "true" : "false", rss_start, rss_after_idle,
           idle_wall_ms, idle_cpu_ms, idle_cpu_pct, hb.count,
           (unsigned)bat0.percent, volt0, curr0, thm0.panel_millic, thm0.battery_millic,
           (unsigned)bat1.percent, volt1, curr1, thm1.panel_millic, thm1.battery_millic,
           test_suspend ? "true" : "false", suspend_ok ? "true" : "false",
           (unsigned)orig_fl.level, (unsigned)orig_fl.warmth,
           (unsigned)sus_fl.level, (unsigned)sus_fl.warmth,
           (unsigned)res_fl.level, (unsigned)res_fl.warmth,
           suspend_idem ? "true" : "false", resume_idem ? "true" : "false",
           pages_shown, soak_wall_ms, soak_cpu_ms, soak_cpu_pct,
           clean_refreshes, page_refreshes, ui_refreshes,
           (unsigned long long)cs.hits, (unsigned long long)cs.misses,
           (unsigned long long)cs.evictions,
           rss_before_soak, rss_after_soak, rss_delta);
    fflush(stdout);

done:
    sk_prefetch_destroy(pf);
    sk_cache_destroy(cache);
    sk_destroy(s);
    sk_loop_destroy(loop);
    sk_power_destroy(pw);
    sk_input_destroy(inp);
    sk_touch_close(touch);
    sk_kindle_close(dev);
    return ok ? 0 : 1;
}
