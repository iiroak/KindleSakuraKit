// SPDX-License-Identifier: GPL-3.0-only
#define _POSIX_C_SOURCE 200809L
#include "sk_device.h"
#include "sk_input.h"
#include "sk_panel.h"
#include "sk_raster.h"
#ifdef SK_HAVE_KINDLE
#include "sakurakit_kindle.h"
#endif
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>

typedef struct {
    uint32_t width, height, frames, interval, ghost;
    const char *scenario, *snapshot, *profile;
    int kindle;
} options;

typedef struct {
    uint64_t draw, present, total;
    uint32_t area;
    int mode;
} sample;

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

static uint64_t nanos(clockid_t clock)
{
    struct timespec ts;
    if (clock_gettime(clock, &ts) != 0) {
        perror("clock_gettime");
        exit(1);
    }
    return (uint64_t)ts.tv_sec * 1000000000 + (uint64_t)ts.tv_nsec;
}

static int number(const char *str, uint32_t *out)
{
    if (!*str || strspn(str, "0123456789") != strlen(str)) return 0;
    char *end;
    unsigned long n = strtoul(str, &end, 10);
    if (*end || n > 65535) return 0;
    *out = (uint32_t)n;
    return 1;
}

static int parse(options *o, int argc, char **argv)
{
    for (int i = 1; i < argc; ++i) {
        const char *key = argv[i];
#ifdef SK_HAVE_KINDLE
        if (!strcmp(key, "--kindle")) {
            o->kindle = 1;
            continue;
        }
#endif
        if (++i == argc) return 0;
        if (!strcmp(key, "--scenario")) o->scenario = argv[i];
        else if (!strcmp(key, "--snapshot")) o->snapshot = argv[i];
        else if (!strcmp(key, "--profile")) {
            const sk_device_profile *dp = sk_device_find(argv[i]);
            if (!dp) return 0;
            o->profile = dp->id;
            o->width = dp->width;
            o->height = dp->height;
            o->interval = dp->default_interval;
        } else {
            uint32_t n;
            if (!number(argv[i], &n)) return 0;
            if (!strcmp(key, "--frames")) o->frames = n;
            else if (!strcmp(key, "--interval")) o->interval = n;
            else if (!strcmp(key, "--ghost")) o->ghost = n;
            else if (!strcmp(key, "--width")) o->width = n;
            else if (!strcmp(key, "--height")) o->height = n;
            else return 0;
        }
    }
    int valid_scene = !strcmp(o->scenario, "pages") || !strcmp(o->scenario, "ui") ||
                      !strcmp(o->scenario, "raster") || !strcmp(o->scenario, "manga") ||
                      !strcmp(o->scenario, "idle");
    return o->width >= 16 && o->height >= 16 && o->width <= SK_MAX_SURFACE_BYTES / o->height &&
           o->frames && o->frames <= 65535 && o->ghost <= 100 &&
           (!o->kindle || (!o->ghost && !o->snapshot && o->width == 1272 && o->height == 1696 &&
                           strcmp(o->scenario, "idle") != 0)) &&
           valid_scene;
}

enum { MANGA_W = 400, MANGA_H = 534 };

static void fill_buf(uint8_t *buf, uint32_t w, uint32_t h,
                     uint32_t x, uint32_t y, uint32_t rw, uint32_t rh, uint8_t gray)
{
    if (x >= w || y >= h) return;
    if (rw > w - x) rw = w - x;
    if (rh > h - y) rh = h - y;
    for (uint32_t row = 0; row < rh; ++row)
        memset(buf + (size_t)(y + row) * w + x, gray, rw);
}

static void draw_border(uint8_t *buf, uint32_t w, uint32_t h,
                        uint32_t x, uint32_t y, uint32_t rw, uint32_t rh, uint32_t t)
{
    fill_buf(buf, w, h, x, y, rw, t, 0);
    fill_buf(buf, w, h, x, y + rh - t, rw, t, 0);
    fill_buf(buf, w, h, x, y, t, rh, 0);
    fill_buf(buf, w, h, x + rw - t, y, t, rh, 0);
}

static void generate_manga(uint8_t *buf)
{
    memset(buf, 255, (size_t)MANGA_W * MANGA_H);
    /* Top wide panel with halftone screentone gradient. */
    uint32_t p1x = 18, p1y = 18, p1w = 364, p1h = 200;
    for (uint32_t y = p1y; y < p1y + p1h; ++y) {
        for (uint32_t x = p1x; x < p1x + p1w; ++x) {
            unsigned tone = 160u + ((y - p1y) * 80u) / p1h;
            if (((x % 4u) == 0u) && ((y % 4u) == 0u)) tone = 34u;
            else if (((x + y) % 6u) == 0u && y < p1y + 90u) tone = 85u;
            buf[(size_t)y * MANGA_W + x] = (uint8_t)tone;
        }
    }
    draw_border(buf, MANGA_W, MANGA_H, p1x, p1y, p1w, p1h, 4);
    /* Speech bubble with simulated text lines. */
    fill_buf(buf, MANGA_W, MANGA_H, 256, 36, 108, 120, 255);
    draw_border(buf, MANGA_W, MANGA_H, 256, 36, 108, 120, 3);
    for (uint32_t line = 0; line < 5; ++line)
        fill_buf(buf, MANGA_W, MANGA_H, 274, 54 + line * 18, 72 - (line & 1u) * 16, 4, 24);

    /* Bottom left & right panels separated by a clean gutter. */
    uint32_t p2y = 236, p2h = 280;
    fill_buf(buf, MANGA_W, MANGA_H, 18, p2y, 174, p2h, 224);
    for (uint32_t y = p2y + 8; y < p2y + p2h - 8; y += 6)
        fill_buf(buf, MANGA_W, MANGA_H, 26, y, 158, 2, 102);
    draw_border(buf, MANGA_W, MANGA_H, 18, p2y, 174, p2h, 4);

    fill_buf(buf, MANGA_W, MANGA_H, 208, p2y, 174, p2h, 240);
    for (uint32_t y = p2y; y < p2y + p2h; ++y) {
        for (uint32_t x = 208; x < 382; ++x) {
            int dx = (int)x - 295, dy = (int)y - (int)(p2y + 140);
            if (dx * dx + dy * dy < 68 * 68)
                buf[(size_t)y * MANGA_W + x] = (uint8_t)(((x ^ y) & 4u) ? 51 : 17);
        }
    }
    draw_border(buf, MANGA_W, MANGA_H, 208, p2y, 174, p2h, 4);
    fill_buf(buf, MANGA_W, MANGA_H, 226, p2y + 20, 90, 74, 255);
    draw_border(buf, MANGA_W, MANGA_H, 226, p2y + 20, 90, 74, 2);
}

static int draw(sk_surface *s, const options *o, uint32_t i, const sk_gray8 *src,
                const sk_gray8 *manga)
{
    if (!strcmp(o->scenario, "ui"))
        return sk_fill(s, (int32_t)(o->width / 4), (int32_t)(o->height / 4),
                       o->width / 4, o->height / 4, (i & 1) ? 255 : 0);
    if (!strcmp(o->scenario, "raster"))
        return sk_raster_draw(s, src, NULL, 0, 0, o->width, o->height,
                              (int)(90 * (i % 4)), SK_BILINEAR | SK_DITHER16);
    if (!strcmp(o->scenario, "manga")) {
        sk_rect fit;
        if (sk_raster_fit(manga, NULL, 0, o->width, o->height, &fit) != SK_OK)
            return SK_INVALID;
        if (sk_fill(s, 0, 0, o->width, o->height, 255) != SK_OK)
            return SK_INVALID;
        if (sk_raster_draw(s, manga, NULL, (int32_t)fit.x, (int32_t)fit.y,
                           fit.width, fit.height, 0, SK_BILINEAR | SK_DITHER16) != SK_OK)
            return SK_INVALID;
        uint32_t bw = o->width / 8;
        if (bw < 2) bw = 2;
        return sk_fill(s, (int32_t)(o->width - bw), 0, bw, 4, (i & 1u) ? 0 : 170);
    }
    for (uint32_t k = 0; k < 16; ++k) {
        uint32_t top = k * o->height / 16;
        uint8_t value = (uint8_t)(((i & 1) ? 15 - k : k) * 17);
        if (sk_fill(s, 0, (int32_t)top, o->width, (k + 1) * o->height / 16 - top, value))
            return SK_INVALID;
    }
    return SK_OK;
}

static int compare(const void *a, const void *b)
{
    uint64_t x = *(const uint64_t *)a, y = *(const uint64_t *)b;
    return (x > y) - (x < y);
}

static void distribution(const char *name, uint64_t *v, uint32_t n)
{
    qsort(v, n, sizeof(*v), compare);
    printf("\"%s\":{\"p50\":%" PRIu64 ",\"p95\":%" PRIu64 ",\"max\":%" PRIu64 "}",
           name, v[(n - 1) / 2], v[(95 * n - 1) / 100], v[n - 1]);
}

static int report(const options *o, const sample *v, uint64_t cpu_ns, uint64_t elapsed_ns,
                  unsigned long rss_start, unsigned long rss_end)
{
    uint64_t *times = malloc(sizeof(*times) * o->frames);
    if (!times) return 1;
    uint32_t counts[3] = {0};
    uint64_t area = 0;
    for (uint32_t i = 0; i < o->frames; ++i) {
        counts[v[i].mode]++;
        area += v[i].area;
    }
    struct rusage usage;
    if (getrusage(RUSAGE_SELF, &usage)) {
        free(times);
        return 1;
    }
    printf("{\"schema\":1,\"backend\":\"%s\",\"scenario\":\"%s\",\"profile\":",
           o->kindle ? "fbink" : "simulated", o->scenario);
    if (o->profile) printf("\"%s\"", o->profile);
    else fputs("null", stdout);
    printf(",\"width\":%u,\"height\":%u,\"frames\":%u,\"interval\":%u,\"ghost_percent\":%u,"
           "\"updates\":{\"ui\":%u,\"page\":%u,\"clean\":%u},\"submitted_pixels\":%" PRIu64 ","
           "\"cpu_ns\":%" PRIu64 ",\"elapsed_ns\":%" PRIu64 ","
           "\"rss_start_kib\":%lu,\"rss_end_kib\":%lu,\"peak_rss_kib\":%ld,",
           o->width, o->height, o->frames, o->interval, o->ghost,
           counts[SK_UI], counts[SK_PAGE], counts[SK_CLEAN], area,
           cpu_ns, elapsed_ns, rss_start, rss_end, usage.ru_maxrss);
    for (uint32_t i = 0; i < o->frames; ++i) times[i] = v[i].draw;
    distribution("draw_ns", times, o->frames);
    putchar(',');
    for (uint32_t i = 0; i < o->frames; ++i) times[i] = v[i].present;
    distribution("present_ns", times, o->frames);
    putchar(',');
    for (uint32_t i = 0; i < o->frames; ++i) times[i] = v[i].total;
    distribution("frame_ns", times, o->frames);
    printf(",\"sequence\":\"");
    for (uint32_t i = 0; i < o->frames; ++i) putchar("UPF"[v[i].mode]);
    puts("\"}");
    free(times);
    return fflush(stdout) != 0 || ferror(stdout);
}

int main(int argc, char **argv)
{
    options o = {1272, 1696, 24, 6, 0, "pages", NULL, NULL, 0};
    if (!parse(&o, argc, argv)) {
        fputs("sakura-bench [--profile ID] [--scenario pages|ui|raster|manga|idle] "
              "[--width W] [--height H] [--frames 1..65535] [--interval N] "
              "[--ghost 0..100] [--snapshot FILE]"
#ifdef SK_HAVE_KINDLE
              " [--kindle]"
#endif
              "\n", stderr);
        return 2;
    }
    int result = 1;
    int is_idle = !strcmp(o.scenario, "idle");
    int is_manga = !strcmp(o.scenario, "manga");
    sample *v = calloc(o.frames, sizeof(*v));
    sk_surface *s = sk_create(o.width, o.height, o.interval);
    sk_panel *p = NULL;
    sk_input *inp = is_idle ? sk_input_create(NULL) : NULL;
    uint8_t *manga_buf = is_manga ? malloc((size_t)MANGA_W * MANGA_H) : NULL;
    sk_gray8 manga_src = {manga_buf, (size_t)MANGA_W * MANGA_H, MANGA_W, MANGA_H, MANGA_W};
#ifdef SK_HAVE_KINDLE
    sk_kindle *device = NULL;
#endif
    uint8_t tile[96 * 128];
    sk_gray8 src = {tile, sizeof tile, 96, 128, 96};
    for (size_t i = 0; i < sizeof tile; i++) tile[i] = (uint8_t)((i / 96) ^ (i % 96 * 3));
    if (!v || !s || (is_idle && !inp) || (is_manga && !manga_buf)) goto done;
    if (is_manga) generate_manga(manga_buf);
#ifdef SK_HAVE_KINDLE
    if (o.kindle) {
        device = sk_kindle_open();
        if (!device) goto done;
    } else
#endif
    {
        p = sk_panel_create(o.width, o.height, o.ghost);
        if (!p) goto done;
    }
    int intent = (!strcmp(o.scenario, "ui") || is_idle) ? SK_UI : SK_PAGE;
    unsigned long rss_start = current_rss_kib();
    uint64_t cpu = nanos(CLOCK_PROCESS_CPUTIME_ID), start = nanos(CLOCK_MONOTONIC);
    for (uint32_t i = 0; i < o.frames; ++i) {
        if (is_idle && i > 0) {
            uint64_t before = nanos(CLOCK_MONOTONIC);
            uint32_t delay = sk_input_timeout(inp, before / 1000000u);
            if (delay != UINT32_MAX) goto done;
            struct timespec req = {0, 5000000L};
            nanosleep(&req, NULL);
            uint64_t end = nanos(CLOCK_MONOTONIC);
            v[i].mode = SK_UI;
            v[i].area = 0;
            v[i].draw = 0;
            v[i].present = 0;
            v[i].total = end - before;
            continue;
        }
        uint64_t before = nanos(CLOCK_MONOTONIC);
        if (draw(s, &o, i, &src, &manga_src) != SK_OK) goto done;
        uint64_t drawn = nanos(CLOCK_MONOTONIC);
        int rc;
#ifdef SK_HAVE_KINDLE
        if (o.kindle) rc = sk_kindle_present(device, s, intent);
        else
#endif
            rc = sk_panel_present(p, s, intent);
        uint64_t end = nanos(CLOCK_MONOTONIC);
        sk_rect r;
        if (rc != SK_OK || sk_last_update(s, &r, &v[i].mode) != SK_OK) goto done;
        v[i].area = r.width * r.height;
        v[i].draw = drawn - before;
        v[i].present = end - drawn;
        v[i].total = end - before;
    }
    uint64_t elapsed = nanos(CLOCK_MONOTONIC) - start;
    cpu = nanos(CLOCK_PROCESS_CPUTIME_ID) - cpu;
    unsigned long rss_end = current_rss_kib();
    if (o.snapshot && sk_panel_save(p, o.snapshot) != SK_OK) goto done;
    result = report(&o, v, cpu, elapsed, rss_start, rss_end);
done:
    if (result) fputs("SakuraBench failed to allocate, submit or save the requested display.\n", stderr);
#ifdef SK_HAVE_KINDLE
    sk_kindle_close(device);
#endif
    sk_panel_destroy(p);
    sk_input_destroy(inp);
    sk_destroy(s);
    free(manga_buf);
    free(v);
    return result;
}
