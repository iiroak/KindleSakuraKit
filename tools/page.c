// SPDX-License-Identifier: GPL-3.0-only
#define _POSIX_C_SOURCE 200809L
#include "sk_image.h"
#include "sk_panel.h"
#ifdef SK_HAVE_KINDLE
#include "sakurakit_kindle.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static double now_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0.0;
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1000000.0;
}

static sk_image *decode(const char *path, unsigned w, unsigned h, unsigned mib)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    sk_image *im = NULL;
    if (fseek(f, 0, SEEK_END) == 0) {
        long len = ftell(f);
        if (len > 0 && len <= 32 * 1024 * 1024 && fseek(f, 0, SEEK_SET) == 0) {
            uint8_t *data = malloc((size_t)len);
            if (data && fread(data, 1, (size_t)len, f) == (size_t)len)
                im = sk_image_decode(data, (size_t)len, w, h, (size_t)mib * 1024 * 1024);
            free(data);
        }
    }
    fclose(f);
    return im;
}

static unsigned integer(const char *arg)
{
    if (!*arg || strlen(arg) > 5 || strspn(arg, "0123456789") != strlen(arg))
        return UINT32_MAX;
    return (unsigned)strtoul(arg, NULL, 10);
}

int main(int argc, char **argv)
{
    unsigned w = 1272, h = 1696, angle = 0, budget = 16, flags = SK_BILINEAR;
    int kindle = 0, custom_size = 0;
    if (argc < 3) goto usage;
#ifdef SK_HAVE_KINDLE
    if (!strcmp(argv[2], "--kindle")) kindle = 1;
#endif
    for (int i = 3; i < argc; ++i) {
        const char *key = argv[i];
        if (!strcmp(key, "--dither")) flags |= SK_DITHER16;
        else if (!strcmp(key, "--nearest")) flags &= ~((unsigned)SK_BILINEAR);
        else {
            if (++i == argc) goto usage;
            unsigned n = integer(argv[i]);
            if (!strcmp(key, "--width")) { w = n; custom_size = 1; }
            else if (!strcmp(key, "--height")) { h = n; custom_size = 1; }
            else if (!strcmp(key, "--rotate")) angle = n;
            else if (!strcmp(key, "--budget-mib")) budget = n;
            else goto usage;
        }
    }
    if (!w || !h || w > 32768 || h > 32768 || w > SK_MAX_SURFACE_BYTES / h ||
        angle > 270 || angle % 90 || !budget || budget > 48 ||
        (!kindle && !strcmp(argv[1], argv[2])))
        goto usage;
#ifdef SK_HAVE_KINDLE
    sk_kindle *dev = NULL;
    if (kindle) {
        dev = sk_kindle_open();
        if (!dev) {
            fputs("Could not open the Kindle display.\n", stderr);
            return 1;
        }
        if (!custom_size) {
            w = sk_kindle_width(dev);
            h = sk_kindle_height(dev);
        }
    }
#else
    (void)custom_size;
#endif
    int swap = angle == 90 || angle == 270;
    double t0 = now_ms();
    sk_image *im = decode(argv[1], swap ? h : w, swap ? w : h, budget);
    double t1 = now_ms();
    if (!im) {
#ifdef SK_HAVE_KINDLE
        sk_kindle_close(dev);
#endif
        fputs("Image not readable, unsupported or over budget.\n", stderr);
        return 1;
    }
    const sk_gray8 *view = sk_image_view(im);
    sk_surface *s = sk_create(w, h, 0);
    sk_rect fit = {0, 0, 0, 0};
    int ok = s && sk_raster_fit(view, NULL, (int)angle, w, h, &fit) == SK_OK &&
             sk_raster_draw(s, view, NULL, (int32_t)fit.x, (int32_t)fit.y, fit.width, fit.height,
                            (int)angle, flags) == SK_OK;
    unsigned dw = view->width, dh = view->height;
    sk_image_destroy(im);
    double t2 = now_ms();
    double t3 = t2;
    if (ok) {
#ifdef SK_HAVE_KINDLE
        if (kindle) {
            ok = sk_kindle_present(dev, s, SK_PAGE) == SK_OK;
            t3 = now_ms();
        } else
#endif
        {
            sk_panel *panel = sk_panel_create(w, h, 0);
            ok = panel && sk_panel_present(panel, s, SK_PAGE) == SK_OK &&
                 sk_panel_save(panel, argv[2]) == SK_OK;
            sk_panel_destroy(panel);
            t3 = now_ms();
        }
    }
    sk_destroy(s);
#ifdef SK_HAVE_KINDLE
    sk_kindle_close(dev);
#endif
    if (!ok) {
        fputs("Could not render or save the page.\n", stderr);
        return 1;
    }
    if (kindle) {
        printf("{\"decoded\":[%u,%u],\"fit\":[%u,%u,%u,%u],"
               "\"decode_ms\":%.2f,\"draw_ms\":%.2f,\"present_ms\":%.2f}\n",
               dw, dh, fit.x, fit.y, fit.width, fit.height,
               t1 - t0, t2 - t1, t3 - t2);
    } else {
        printf("{\"decoded\":[%u,%u],\"fit\":[%u,%u,%u,%u]}\n",
               dw, dh, fit.x, fit.y, fit.width, fit.height);
    }
    return 0;
usage:
#ifdef SK_HAVE_KINDLE
    fputs("sakura-page input (output.pgm | --kindle) [--width W] [--height H] [--budget-mib N] "
          "[--rotate 0|90|180|270] [--nearest] [--dither]\n", stderr);
#else
    fputs("sakura-page input output.pgm [--width W] [--height H] [--budget-mib N] "
          "[--rotate 0|90|180|270] [--nearest] [--dither]\n", stderr);
#endif
    return 2;
}
