// SPDX-License-Identifier: GPL-3.0-only
#include "sk_text.h"
#include "sk_panel.h"
#undef NDEBUG
#include <assert.h>
#include <string.h>

static sk_text_metrics measure(sk_font *f, const char *text)
{
    sk_text_metrics m;
    assert(sk_text_measure(f, text, &m) == SK_OK);
    return m;
}

static void validation(sk_font *f)
{
    assert(!sk_text_open(NULL, 24));
    assert(!sk_text_open("", 24));
    assert(!sk_text_open("/dev/null", 24));
    assert(!sk_text_open("invalid", 0));
    sk_text_close(NULL);
    sk_text_metrics m = {.advance = -1};
    assert(sk_text_measure(NULL, "A", &m) == SK_INVALID);
    assert(sk_text_measure(f, NULL, &m) == SK_INVALID);
    assert(sk_text_measure(f, "A", NULL) == SK_INVALID);
    const char *bad[] = {"\xc0\x80", "\x80", "a\xc2", "\xed\xa0\x80", "\xf4\x90\x80\x80",
                         "first\nsecond", "a\tb", "abc\xe2\x80\xa9"};
    for (size_t i = 0; i < sizeof bad / sizeof bad[0]; ++i) {
        assert(sk_text_measure(f, bad[i], &m) == SK_INVALID);
        assert(m.advance == -1);
    }
    char long_run[4098];
    memset(long_run, ' ', sizeof long_run);
    long_run[4097] = 0;
    assert(sk_text_measure(f, long_run, &m) == SK_INVALID);
    long_run[4096] = 0;
    assert(measure(f, long_run).glyphs == 4096);
    assert(measure(f, "\xef\xbf\xbd").glyphs == 1);
    assert(!measure(f, "").advance);
    m = measure(f, " ");
    assert(m.advance > 0 && !m.width && !m.height);
}

static void clip(sk_font *f)
{
    sk_surface *ref = sk_create(128, 96, 0);
    sk_surface *part = sk_create(33, 27, 0);
    assert(ref && part);
    const char *text = "Ágíy";
    assert(sk_text_draw(ref, f, text, 30, 49, 51) == SK_OK);
    for (uint32_t y = 0; y < 69; y += 9) {
        for (uint32_t x = 0; x < 95; x += 11) {
            assert(sk_fill(part, 0, 0, 33, 27, 255) == SK_OK);
            int rc = sk_text_draw(part, f, text, 30 - (int32_t)x, 49 - (int32_t)y, 51);
            assert(rc == SK_OK || rc == SK_IDLE);
            for (uint32_t row = 0; row < 27; ++row)
                assert(!memcmp(sk_pixels(ref) + (y + row) * 128 + x, sk_pixels(part) + row * 33, 33));
        }
    }
    assert(sk_text_draw(part, f, text, INT32_MIN, INT32_MAX, 0) == SK_IDLE);
    assert(sk_text_draw(part, f, text, INT32_MAX, INT32_MIN, 0) == SK_IDLE);
    sk_destroy(ref);
    sk_destroy(part);
}

static void antialias(sk_font *f)
{
    sk_surface *s = sk_create(128, 64, 0);
    sk_panel *p = sk_panel_create(128, 64, 0);
    assert(s && p);
    assert(sk_panel_present(p, s, SK_UI) == SK_OK);
    assert(sk_text_draw(NULL, f, "A", 3, 40, 0) == SK_INVALID);
    assert(sk_text_draw(s, f, "\x80", 3, 40, 0) == SK_INVALID);
    assert(sk_text_draw(s, f, "A", 3, 40, 255) == SK_IDLE);
    assert(sk_text_draw(s, f, " ", 3, 40, 0) == SK_IDLE);
    assert(sk_panel_present(p, s, SK_UI) == SK_IDLE);
    sk_text_metrics m = measure(f, "A");
    assert(sk_text_draw(s, f, "A", 3, 40, 0) == SK_OK);
    assert(sk_panel_present(p, s, SK_UI) == SK_OK);
    sk_rect area;
    int mode;
    assert(sk_panel_last(p, &area, &mode) == SK_OK && mode == SK_UI);
    assert((int32_t)area.x >= 3 + m.left && (int32_t)area.y >= 40 + m.top);
    assert(area.x + area.width <= (uint32_t)(3 + m.left) + m.width);
    assert(area.y + area.height <= (uint32_t)(40 + m.top) + m.height);
    assert(sk_fill(s, 0, 0, 128, 64, 64) == SK_OK);
    assert(sk_text_draw(s, f, "A", 3, 40, 192) == SK_OK);
    unsigned edges = 0;
    for (unsigned i = 0; i < 128 * 64; ++i) {
        unsigned a = 255u - sk_panel_pixels(p)[i];
        if (a && a < 255) ++edges;
        assert(sk_pixels(s)[i] == (a * 192 + (255 - a) * 64 + 127) / 255);
    }
    assert(edges > 0);
    sk_panel_destroy(p);
    sk_destroy(s);
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    assert(!sk_text_open(argv[1], 0) && !sk_text_open(argv[1], 257));
    sk_font *f = sk_text_open(argv[1], 32);
    assert(f);
    validation(f);
    int32_t ascender = 0, height = 0;
    assert(sk_text_has(f, 'A') && !sk_text_has(f, 0xe000 + 0x1f00));
    assert(!sk_text_has(NULL, 'A'));
    assert(sk_text_line(f, &ascender, &height) == SK_OK);
    assert(ascender > 0 && ascender <= height);
    assert(sk_text_line(f, NULL, &height) == SK_INVALID);
    assert(measure(f, "AV").advance < measure(f, "A").advance + measure(f, "V").advance);
    assert(measure(f, "ffi").glyphs < 3);
    assert(measure(f, "e\xcc\x81").advance == measure(f, "é").advance);
    assert(measure(f, "لا").glyphs == 1);
    clip(f);
    antialias(f);
    /* Verify repeated measure/draw via the glyph cache yields identical output. */
    sk_surface *s1 = sk_create(128, 64, 0), *s2 = sk_create(128, 64, 0);
    assert(s1 && s2);
    sk_text_metrics m1 = measure(f, "Kindle");
    sk_text_metrics m2 = measure(f, "Kindle");
    assert(m1.advance == m2.advance && m1.left == m2.left && m1.top == m2.top &&
           m1.width == m2.width && m1.height == m2.height && m1.glyphs == m2.glyphs);
    assert(sk_text_draw(s1, f, "Kindle", 4, 40, 0) == SK_OK);
    assert(sk_text_draw(s2, f, "Kindle", 4, 40, 0) == SK_OK);
    assert(!memcmp(sk_pixels(s1), sk_pixels(s2), 128 * 64));
    sk_destroy(s1);
    sk_destroy(s2);
    sk_text_close(f);
    return 0;
}
