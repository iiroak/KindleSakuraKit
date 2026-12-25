// SPDX-License-Identifier: GPL-3.0-only
#define _POSIX_C_SOURCE 200809L
/* Reference card for checking levels, contrast, fine lines and refresh cadence. */
#include "sk_layout.h"
#include "sk_panel.h"
#include "sk_text.h"
#ifdef SK_HAVE_KINDLE
#include "sakurakit_kindle.h"
#endif
#include <stdio.h>
#include <string.h>
#include <time.h>

static double now_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0.0;
    return (double)ts.tv_sec * 1000.0 + (double)ts.tv_nsec / 1000000.0;
}

enum { W = 1272, H = 1696, LEFT = 80, RIGHT = W - LEFT, SPAN = RIGHT - LEFT };
static int label(sk_surface *s, sk_font *font, const char *text, int x, int y, int align, uint8_t gray)
{
    sk_text_metrics m;
    if (sk_text_measure(font, text, &m) != SK_OK) return 0;
    x -= m.left + (int)m.width * align / 2;
    return sk_text_draw(s, font, text, x, y, gray) == SK_OK;
}

static int chart(sk_surface *s, sk_font *small, sk_font *title, sk_font *body, sk_font *large)
{
    char buf[40];
    if (!label(s, body, "KindleSakuraKit", LEFT, 96, 0, 0) ||
        !label(s, small, "SAKURA BENCH    /    01", RIGHT, 96, 2, 51)) return 0;
    sk_fill(s, LEFT, 132, SPAN, 3, 0);
    if (!label(s, title, "Prueba de pantalla", LEFT, 274, 0, 0) ||
        !label(s, body, "1272 × 1696 px     /     Gris de 8 bits     /     16 niveles", LEFT, 351, 0, 68))
        return 0;
    sk_grid levels = {{LEFT, 420, SPAN, 400}, 8, 200, 16, 0};
    sk_rect cell;
    for (unsigned i = 0; i < levels.count; ++i) {
        if (sk_grid_cell(&levels, i, &cell) != SK_OK) return 0;
        int x = (int)cell.x, y = (int)cell.y;
        sk_fill(s, x, y, cell.width, cell.height, (uint8_t)(i * 17));
        snprintf(buf, sizeof buf, "%02u", i);
        if (!label(s, body, buf, x + (int)cell.width / 2, y + 112, 1, i < 8 ? 255 : 0)) return 0;
    }
    sk_fill(s, LEFT, 819, SPAN, 1, 0);
    sk_fill(s, RIGHT - 1, 420, 1, 400, 0);
    if (!label(s, small, "01    /    DETALLE", LEFT, 910, 0, 51) ||
        !label(s, small, "02    /    CONTRASTE", 668, 910, 0, 51)) return 0;
    for (int i = 1; i <= 4; ++i) {
        int y = 961 + (i - 1) * 68;
        snprintf(buf, sizeof buf, "%d px", i);
        if (!label(s, small, buf, LEFT, y + 31, 0, 0)) return 0;
        for (int x = LEFT + 100; x + i <= 602; x += i * 2)
            sk_fill(s, x, y, (uint32_t)i, 40, 0);
    }
    sk_fill(s, 668, 959, RIGHT - 668, 126, 0);
    if (!label(s, large, "Á é ñ  0 8", 930, 1046, 1, 255) ||
        !label(s, large, "Á é ñ  0 8", 930, 1172, 1, 0)) return 0;
    sk_fill(s, LEFT, 1274, SPAN, 2, 0);
    if (!label(s, small, "03    /    LIMPIEZA CADA SEIS PASOS", LEFT, 1347, 0, 51)) return 0;
    /* Derive the sequence from the real policy using a one-pixel test surface. */
    sk_surface *probe = sk_create(1, 1, 6);
    sk_panel *p = sk_panel_create(1, 1, 0);
    int ok = probe && p;
    for (int i = 0; ok && i < 13; ++i) {
        int mode;
        sk_rect r;
        if (sk_fill(probe, 0, 0, 1, 1, (uint8_t)i) != SK_OK ||
            sk_panel_present(p, probe, SK_PAGE) != SK_OK ||
            sk_panel_last(p, &r, &mode) != SK_OK) { ok = 0; break; }
        int x = LEFT + i * 86;
        sk_fill(s, x, 1402, 80, 86, mode == SK_CLEAN ? 0 : 221);
        snprintf(buf, sizeof buf, "%d", i + 1);
        ok = label(s, body, buf, x + 40, 1459, 1, mode == SK_CLEAN ? 255 : 0);
    }
    sk_panel_destroy(p);
    sk_destroy(probe);
    return ok && label(s, small, "Negro  /  limpieza completa", LEFT, 1568, 0, 0) &&
           label(s, small, "Gris  /  cambio de página", RIGHT, 1568, 2, 51);
}

int main(int argc, char **argv)
{
    if (argc != 3) {
#ifdef SK_HAVE_KINDLE
        fputs("sakura-chart FONT.ttf (OUT.pgm | --kindle)\n", stderr);
#else
        fputs("sakura-chart FONT.ttf OUT.pgm\n", stderr);
#endif
        return 2;
    }
    int kindle = 0;
#ifdef SK_HAVE_KINDLE
    if (!strcmp(argv[2], "--kindle")) kindle = 1;
#endif
    double t0 = now_ms();
    sk_surface *s = sk_create(W, H, 0);
    sk_font *small = sk_text_open(argv[1], 27), *title = sk_text_open(argv[1], 99);
    sk_font *body = sk_text_open(argv[1], 37), *large = sk_text_open(argv[1], 65);
    int ok = s && small && title && body && large && chart(s, small, title, body, large);
    sk_text_close(small);
    sk_text_close(title);
    sk_text_close(body);
    sk_text_close(large);
    double t1 = now_ms();
    double t2 = t1;
#ifdef SK_HAVE_KINDLE
    if (kindle) {
        sk_kindle *dev = ok ? sk_kindle_open() : NULL;
        ok = dev && sk_kindle_present(dev, s, SK_CLEAN) == SK_OK;
        sk_kindle_close(dev);
        t2 = now_ms();
    } else
#endif
    {
        sk_panel *p = sk_panel_create(W, H, 0);
        ok = ok && p && sk_panel_present(p, s, SK_UI) == SK_OK && sk_panel_save(p, argv[2]) == SK_OK;
        sk_panel_destroy(p);
        t2 = now_ms();
    }
    sk_destroy(s);
    if (!ok) {
        fputs("Could not render the reference card.\n", stderr);
        return 1;
    }
    if (kindle)
        printf("{\"ok\":true,\"width\":%u,\"height\":%u,\"draw_ms\":%.2f,\"present_ms\":%.2f}\n",
               (unsigned)W, (unsigned)H, t1 - t0, t2 - t1);
    return 0;
}
