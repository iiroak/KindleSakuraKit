// SPDX-License-Identifier: GPL-3.0-only
#include "sakurakit_kindle.h"
#include <stdio.h>
#include <string.h>

int main(int argc, char **argv)
{
    if (argc != 2 || strcmp(argv[1], "--show-grays")) {
        fprintf(stderr, "Usage with exclusive access to a PW12 display: %s --show-grays\n", argv[0]);
        return 2;
    }
    sk_kindle *device = sk_kindle_open();
    if (!device) {
        fputs("Cannot open a supported Paperwhite 12 grayscale screen.\n", stderr);
        return 1;
    }
    uint32_t w = sk_kindle_width(device), h = sk_kindle_height(device);
    sk_surface *s = sk_create(w, h, 6);
    if (s) {
        for (uint32_t i = 0; i < 16; ++i)
            sk_fill(s, 0, (int32_t)(h * i / 16), w, h / 16, (uint8_t)(17 * i));
    }
    int rc = sk_kindle_present(device, s, SK_CLEAN);
    sk_destroy(s);
    sk_kindle_close(device);
    if (rc != SK_OK) fputs("Display update failed.\n", stderr);
    return rc == SK_OK ? 0 : 1;
}
