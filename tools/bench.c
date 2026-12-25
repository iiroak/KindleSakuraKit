// SPDX-License-Identifier: GPL-3.0-only
#define _POSIX_C_SOURCE 200809L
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

typedef struct {
    uint32_t width, height, frames, interval, ghost;
    const char *scenario, *snapshot;
    int kindle;
} options;

typedef struct {
    uint64_t draw, present, total;
    uint32_t area;
    int mode;
} sample;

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
        else {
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
    return o->width >= 16 && o->height >= 16 && o->width <= SK_MAX_SURFACE_BYTES / o->height &&
           o->frames && o->frames <= 4096 && o->ghost <= 100 &&
           (!o->kindle || (!o->ghost && !o->snapshot && o->width == 1272 && o->height == 1696)) &&
           (!strcmp(o->scenario, "pages") || !strcmp(o->scenario, "ui") || !strcmp(o->scenario, "raster"));
}

static int draw(sk_surface *s, const options *o, uint32_t i, const sk_gray8 *src)
{
    if (!strcmp(o->scenario, "ui"))
        return sk_fill(s, (int32_t)(o->width / 4), (int32_t)(o->height / 4),
                       o->width / 4, o->height / 4, (i & 1) ? 255 : 0);
    if (!strcmp(o->scenario, "raster"))
        return sk_raster_draw(s, src, NULL, 0, 0, o->width, o->height,
                              (int)(90 * (i % 4)), SK_BILINEAR | SK_DITHER16);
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

static int report(const options *o, const sample *v, uint64_t cpu_ns, uint64_t elapsed_ns)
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
    printf("{\"schema\":1,\"backend\":\"%s\",\"scenario\":\"%s\","
           "\"width\":%u,\"height\":%u,\"frames\":%u,\"interval\":%u,\"ghost_percent\":%u,"
           "\"updates\":{\"ui\":%u,\"page\":%u,\"clean\":%u},\"submitted_pixels\":%" PRIu64 ","
           "\"cpu_ns\":%" PRIu64 ",\"elapsed_ns\":%" PRIu64 ",\"peak_rss_kib\":%ld,",
           o->kindle ? "fbink" : "simulated", o->scenario, o->width, o->height, o->frames,
           o->interval, o->ghost, counts[SK_UI], counts[SK_PAGE], counts[SK_CLEAN], area,
           cpu_ns, elapsed_ns, usage.ru_maxrss);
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
    options o = {1272, 1696, 24, 6, 0, "pages", NULL, 0};
    if (!parse(&o, argc, argv)) {
        fputs("sakura-bench [--scenario pages|ui|raster] [--width W] [--height H] "
              "[--frames 1..4096] [--interval N] [--ghost 0..100] [--snapshot FILE]"
#ifdef SK_HAVE_KINDLE
              " [--kindle]"
#endif
              "\n", stderr);
        return 2;
    }
    int result = 1;
    sample *v = calloc(o.frames, sizeof(*v));
    sk_surface *s = sk_create(o.width, o.height, o.interval);
    sk_panel *p = NULL;
#ifdef SK_HAVE_KINDLE
    sk_kindle *device = NULL;
#endif
    uint8_t tile[96 * 128];
    sk_gray8 src = {tile, sizeof tile, 96, 128, 96};
    for (size_t i = 0; i < sizeof tile; i++) tile[i] = (uint8_t)((i / 96) ^ (i % 96 * 3));
    if (!v || !s) goto done;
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
    int intent = !strcmp(o.scenario, "ui") ? SK_UI : SK_PAGE;
    uint64_t cpu = nanos(CLOCK_PROCESS_CPUTIME_ID), start = nanos(CLOCK_MONOTONIC);
    for (uint32_t i = 0; i < o.frames; ++i) {
        uint64_t before = nanos(CLOCK_MONOTONIC);
        if (draw(s, &o, i, &src) != SK_OK) goto done;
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
    if (o.snapshot && sk_panel_save(p, o.snapshot) != SK_OK) goto done;
    result = report(&o, v, cpu, elapsed);
done:
    if (result) fputs("SakuraBench failed to allocate, submit or save the requested display.\n", stderr);
#ifdef SK_HAVE_KINDLE
    sk_kindle_close(device);
#endif
    sk_panel_destroy(p);
    sk_destroy(s);
    free(v);
    return result;
}
