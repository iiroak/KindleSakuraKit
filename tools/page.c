// SPDX-License-Identifier: GPL-3.0-only
#include "sk_image.h"
#include "sk_panel.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
    if (argc < 3) goto usage;
    for (int i = 3; i < argc; ++i) {
        const char *key = argv[i];
        if (!strcmp(key, "--dither")) flags |= SK_DITHER16;
        else if (!strcmp(key, "--nearest")) flags &= ~((unsigned)SK_BILINEAR);
        else {
            if (++i == argc) goto usage;
            unsigned n = integer(argv[i]);
            if (!strcmp(key, "--width")) w = n;
            else if (!strcmp(key, "--height")) h = n;
            else if (!strcmp(key, "--rotate")) angle = n;
            else if (!strcmp(key, "--budget-mib")) budget = n;
            else goto usage;
        }
    }
    if (!w || !h || w > 32768 || h > 32768 || w > SK_MAX_SURFACE_BYTES / h ||
        angle > 270 || angle % 90 || !budget || budget > 48 || !strcmp(argv[1], argv[2]))
        goto usage;
    int swap = angle == 90 || angle == 270;
    sk_image *im = decode(argv[1], swap ? h : w, swap ? w : h, budget);
    if (!im) {
        fputs("Image not readable, unsupported or over budget.\n", stderr);
        return 1;
    }
    const sk_gray8 *view = sk_image_view(im);
    sk_surface *s = sk_create(w, h, 0);
    sk_rect fit;
    int ok = s && sk_raster_fit(view, NULL, (int)angle, w, h, &fit) == SK_OK &&
             sk_raster_draw(s, view, NULL, (int32_t)fit.x, (int32_t)fit.y, fit.width, fit.height,
                            (int)angle, flags) == SK_OK;
    unsigned dw = view->width, dh = view->height;
    sk_image_destroy(im);
    if (ok) {
        sk_panel *panel = sk_panel_create(w, h, 0);
        ok = panel && sk_panel_present(panel, s, SK_PAGE) == SK_OK &&
             sk_panel_save(panel, argv[2]) == SK_OK;
        sk_panel_destroy(panel);
    }
    sk_destroy(s);
    if (!ok) {
        fputs("Could not render or save the page.\n", stderr);
        return 1;
    }
    printf("{\"decoded\":[%u,%u],\"fit\":[%u,%u,%u,%u]}\n",
           dw, dh, fit.x, fit.y, fit.width, fit.height);
    return 0;
usage:
    fputs("sakura-page input output.pgm [--width W] [--height H] [--budget-mib N] "
          "[--rotate 0|90|180|270] [--nearest] [--dither]\n", stderr);
    return 2;
}
