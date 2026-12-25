// SPDX-License-Identifier: GPL-3.0-only
#include "sk_input.h"
#include "sk_panel.h"
#include "sk_raster.h"
#include <SDL3/SDL.h>
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

enum { SIDE = 400 };
typedef struct {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    sk_surface *surface;
    sk_panel *panel;
    sk_input *input;
    int w, h, page, zoom, pan_x, pan_y, turn;
    int start_x, start_y, start_zoom;
    unsigned ghost, interval;
    bool marked, dither, dragging, done, test, snapshot;
    const char *capture, *pgm;
    uint8_t *loaded;
    sk_gray8 image;
    sk_rect viewport, crop;
} emulator;

/* Fixed source resolution makes the zoom and resampling tests reproducible. */
static uint8_t chart[SIDE * SIDE];

/* The P5 header has one whitespace byte after maxval. Everything beyond
 * that point (including spaces, LF and '#') is pixel data. */
static int header_char(FILE *f, unsigned *budget)
{
    if (!*budget) return EOF;
    --*budget;
    return fgetc(f);
}

static unsigned header_number(FILE *f, unsigned *budget)
{
    int c;
    do {
        c = header_char(f, budget);
        if (c == '#')
            while (c != '\n' && c != EOF) c = header_char(f, budget);
    } while (isspace(c));
    unsigned value = 0;
    while (isdigit(c)) {
        value = value * 10u + (unsigned)(c - '0');
        if (value > 65535) return 0;
        c = header_char(f, budget);
    }
    return isspace(c) ? value : 0;
}

static bool load_page(emulator *e)
{
    FILE *f = fopen(e->pgm, "rb");
    if (!f) return false;
    bool ok = false;
    unsigned budget = 4096;
    if (fgetc(f) == 'P' && fgetc(f) == '5' && isspace(fgetc(f))) {
        unsigned w = header_number(f, &budget);
        unsigned h = header_number(f, &budget);
        if (w && h && w <= SK_MAX_SURFACE_BYTES / h && header_number(f, &budget) == 255) {
            size_t n = (size_t)w * h;
            e->loaded = malloc(n);
            if (e->loaded && fread(e->loaded, 1, n, f) == n && fgetc(f) == EOF && !ferror(f)) {
                e->image = (sk_gray8){e->loaded, n, w, h, w};
                ok = true;
            }
        }
    }
    fclose(f);
    return ok;
}

static void pattern(int page)
{
    for (int y = 0; y < SIDE; ++y) {
        for (int x = 0; x < SIDE; ++x) {
            int dx = x - 268, dy = y - 121;
            int color = 74 + y * 164 / SIDE;
            if (page == 0) {
                if (dx * dx + dy * dy < 58 * 58) color = 255;
                if (y > 90 + abs(x - 117) * 3 / 4) color = 99;
                if (y > 95 + abs(x - 113) * 2 / 5 && y < 186 - x / 5) color = 232;
                if (y > 176 + abs(x - 345) / 2) color = 52;
                if (y > 218 + x / 3) color = 22;
                if (y > 304) color = 227 - (y - 304) / 2;
                if (y > 304 && y % 10 < 2 && abs(dx + (y % 17) * 2) < 46) color = 252;
                if (y > 314 + abs(x - 90) / 4) color = 8;
            } else if (page == 1) {
                int period = 1 + x / 50;
                color = ((y / period + (y >= SIDE / 2 ? x / period : 0)) % 2) * 255;
            } else {
                dx = x - SIDE / 2;
                dy = y - SIDE / 2;
                color = ((dx * dx + dy * dy) / 96) % 256;
            }
            chart[y * SIDE + x] = (uint8_t)color;
        }
    }
}

static bool redraw(emulator *e)
{
    return SDL_RenderClear(e->renderer) &&
           SDL_RenderTexture(e->renderer, e->texture, NULL, NULL) &&
           SDL_RenderPresent(e->renderer);
}

static bool present(emulator *e, int intent)
{
    if (sk_panel_present(e->panel, e->surface, intent) != SK_OK) return false;
    sk_rect area;
    int mode;
    if (sk_panel_last(e->panel, &area, &mode) != SK_OK) return false;
    SDL_Rect rect = {(int)area.x, (int)area.y, (int)area.width, (int)area.height};
    void *dst;
    int pitch;
    if (!SDL_LockTexture(e->texture, &rect, &dst, &pitch)) return false;
    for (int y = 0; y < rect.h; ++y) {
        const uint8_t *row = sk_panel_pixels(e->panel) + (rect.y + y) * e->w + rect.x;
        uint8_t *out = (uint8_t *)dst + (size_t)y * pitch;
        for (int x = 0; x < rect.w; ++x) {
            out[0] = out[1] = out[2] = row[x];
            out[3] = 255;
            out += 4;
        }
    }
    SDL_UnlockTexture(e->texture);

    char status[160];
    snprintf(status, sizeof status, "KindleSakuraKit | %dx%d | %d/%d | %s %dx%d | %d%% | ghost %u%%",
             e->w, e->h, e->page + 1, e->pgm ? 1 : 3, mode == SK_CLEAN ? "CLEAN" : mode == SK_PAGE ? "PAGE" : "UI",
             rect.w, rect.h, e->zoom, e->ghost);
    return SDL_SetWindowTitle(e->window, status) && redraw(e);
}

static int clamp(int value, int limit)
{
    return value < 0 ? 0 : value > limit ? limit : value;
}

static int chart_size(const emulator *e)
{
    return (e->w < e->h ? e->w : e->h) * 7 / 8;
}

static void marker(emulator *e)
{
    int image = chart_size(e), side = image / 24;
    sk_fill(e->surface, (e->w + image) / 2 - side, (e->h - image) / 4 - side / 2,
            side, side, e->marked ? 0 : 209);
}

static bool draw(emulator *e, int intent)
{
    const sk_gray8 *image = &e->image;
    int w = (int)image->width, h = (int)image->height;
    int cw = w * 100 / e->zoom, ch = h * 100 / e->zoom;
    if (!cw) cw = 1;
    if (!ch) ch = 1;
    int x = (w - cw) / 2, y = (h - ch) / 2;
    e->pan_x = clamp(e->pan_x + x, w - cw) - x;
    e->pan_y = clamp(e->pan_y + y, h - ch) - y;
    e->crop = (sk_rect){(uint32_t)(x + e->pan_x), (uint32_t)(y + e->pan_y),
                        (uint32_t)cw, (uint32_t)ch};
    int side = chart_size(e);
    int left = (e->w - side) / 2, top = (e->h - side) / 2;
    if (e->pgm) {
        if (sk_raster_fit(image, NULL, e->turn, e->w, e->h, &e->viewport) != SK_OK) return false;
    } else {
        e->viewport = (sk_rect){left, top, side, side};
    }
    sk_fill(e->surface, 0, 0, e->w, e->h, 255);
    unsigned flags = SK_BILINEAR | (e->dither ? SK_DITHER16 : 0);
    const sk_rect *v = &e->viewport;
    if (sk_raster_draw(e->surface, image, &e->crop, v->x, v->y, v->width, v->height,
                       e->turn, flags) != SK_OK) return false;
    if (e->pgm) return present(e, intent);
    int bar = side / 16;
    for (int i = 0; i < 16; ++i)
        sk_fill(e->surface, (e->w - bar * 16) / 2 + bar * i, e->h - top / 2 - bar / 4,
                bar, bar / 2, (uint8_t)(i * 17));
    for (int i = 0; i < 3; ++i)
        sk_fill(e->surface, left + i * bar, top / 2, bar * 3 / 4, bar / 4, e->page == i ? 0 : 199);
    marker(e);
    return present(e, intent);
}

static bool turn_page(emulator *e, int delta)
{
    if (e->pgm && delta) return true;
    e->page = (e->page + 3 + delta) % 3;
    e->zoom = 100;
    e->pan_x = e->pan_y = 0;
    if (!e->pgm) {
        pattern(e->page);
        e->image = (sk_gray8){chart, sizeof chart, SIDE, SIDE, SIDE};
    }
    return draw(e, SK_PAGE);
}

static bool zoom(emulator *e, int percent)
{
    percent = 100 + clamp(percent - 100, 300);
    if (percent == e->zoom) return true;
    e->zoom = percent;
    return draw(e, SK_UI);
}

static bool gesture(emulator *e, int action, uint64_t id, int x, int y)
{
    sk_gesture g;
    int status = sk_input_feed(e->input, action, id, clamp(x, e->w - 1), clamp(y, e->h - 1),
                               SDL_GetTicks(), &g);
    /* Ignore excess fingers or the end of a contact lost on focus change. */
    if (status == SK_INVALID) return true;
    if (action == SK_INPUT_DOWN) {
        e->start_x = e->pan_x;
        e->start_y = e->pan_y;
        e->start_zoom = e->zoom;
    }
    if (status != SK_OK) return status == SK_IDLE;
    switch (g.type) {
    case SK_GESTURE_TAP:
        return turn_page(e, g.x < e->w / 2 ? -1 : 1);
    case SK_GESTURE_HOLD:
        return present(e, SK_CLEAN);
    case SK_GESTURE_SWIPE:
        if (e->zoom == 100)
            return abs(g.dx) <= abs(g.dy) || turn_page(e, g.dx < 0 ? 1 : -1);
        break;
    case SK_GESTURE_PAN:
    case SK_GESTURE_PAN_END:
        if (e->zoom == 100) return true;
        break;
    case SK_GESTURE_PINCH:
    case SK_GESTURE_PINCH_END:
        return zoom(e, (int)((uint64_t)e->start_zoom * g.scale_milli / 1000));
    default:
        return true;
    }
    /* Transform the viewport displacement back into source coordinates. */
    bool rotated = e->turn == 90 || e->turn == 270;
    int dx = (int)((int64_t)g.dx * (rotated ? e->crop.height : e->crop.width) / e->viewport.width);
    int dy = (int)((int64_t)g.dy * (rotated ? e->crop.width : e->crop.height) / e->viewport.height);
    for (int i = 0; i < e->turn; i += 90) {
        int tmp = dx;
        dx = dy;
        dy = -tmp;
    }
    if (e->pan_x == e->start_x - dx && e->pan_y == e->start_y - dy) return true;
    e->pan_x = e->start_x - dx;
    e->pan_y = e->start_y - dy;
    return draw(e, SK_UI);
}

static bool save(emulator *e, const char *path)
{
    struct stat input, output;
    if (e->pgm && stat(e->pgm, &input) == 0 && stat(path, &output) == 0 &&
        input.st_dev == output.st_dev && input.st_ino == output.st_ino) {
        fputs("Input and output refer to the same file.\n", stderr);
        return false;
    }
    if (sk_panel_save(e->panel, path) == SK_OK) return true;
    fprintf(stderr, "Cannot save %s\n", path);
    return false;
}

static bool key(emulator *e, SDL_Keycode code)
{
    switch (code) {
    case SDLK_ESCAPE: e->done = true; break;
    case SDLK_LEFT: return turn_page(e, -1);
    case SDLK_RIGHT: case SDLK_SPACE: return turn_page(e, 1);
    case SDLK_RETURN: return present(e, SK_CLEAN);
    case SDLK_MINUS: return zoom(e, e->zoom - 25);
    case SDLK_PLUS: case SDLK_EQUALS: return zoom(e, e->zoom + 25);
    case SDLK_0: return zoom(e, 100);
    case SDLK_R: e->turn = (e->turn + 90) % 360; return draw(e, SK_UI);
    case SDLK_D: e->dither = !e->dither; return draw(e, SK_UI);
    case SDLK_M:
        if (e->pgm) return true;
        e->marked = !e->marked;
        marker(e);
        return present(e, SK_UI);
    case SDLK_S: return save(e, e->capture ? e->capture : "sakura-emu.pgm");
    default: break;
    }
    return true;
}

static bool event(emulator *e, SDL_Event *ev)
{
    switch (ev->type) {
    case SDL_EVENT_QUIT: e->done = true; break;
    case SDL_EVENT_WINDOW_EXPOSED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
        return redraw(e);
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_FINGER_CANCELED:
        e->dragging = false;
        return gesture(e, SK_INPUT_CANCEL, 0, 0, 0);
    case SDL_EVENT_KEY_DOWN: return key(e, ev->key.key);
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (ev->button.button != SDL_BUTTON_LEFT || ev->button.which == SDL_TOUCH_MOUSEID) break;
        if (!SDL_ConvertEventToRenderCoordinates(e->renderer, ev)) return false;
        if (ev->type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
            if (ev->button.x < 0 || ev->button.y < 0 ||
                ev->button.x >= e->w || ev->button.y >= e->h) break;
            e->dragging = true;
        } else {
            if (!e->dragging) break;
            e->dragging = false;
        }
        return gesture(e, e->dragging ? SK_INPUT_DOWN : SK_INPUT_UP, 0,
                       (int)ev->button.x, (int)ev->button.y);
    case SDL_EVENT_MOUSE_MOTION:
        if (!e->dragging || ev->motion.which == SDL_TOUCH_MOUSEID) break;
        if (!SDL_ConvertEventToRenderCoordinates(e->renderer, ev)) return false;
        return gesture(e, SK_INPUT_MOVE, 0, (int)ev->motion.x, (int)ev->motion.y);
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_MOTION:
        if (ev->tfinger.touchID == SDL_MOUSE_TOUCHID) break;
        if (!SDL_ConvertEventToRenderCoordinates(e->renderer, ev)) return false;
        if (ev->type == SDL_EVENT_FINGER_DOWN && (ev->tfinger.x < 0 || ev->tfinger.y < 0 ||
            ev->tfinger.x >= e->w || ev->tfinger.y >= e->h)) break;
        return gesture(e, ev->type == SDL_EVENT_FINGER_DOWN ? SK_INPUT_DOWN :
                          ev->type == SDL_EVENT_FINGER_UP ? SK_INPUT_UP : SK_INPUT_MOVE,
                       ev->tfinger.fingerID, (int)ev->tfinger.x, (int)ev->tfinger.y);
    default: break;
    }
    return true;
}

static bool self_test(emulator *e)
{
    int w, h, mode;
    sk_rect area;
    if (!SDL_GetWindowSize(e->window, &w, &h)) return false;
    SDL_Event actions[] = {
        {.button = {.type = SDL_EVENT_MOUSE_BUTTON_DOWN, .x = w * .75f, .y = h * .5f,
                    .button = SDL_BUTTON_LEFT, .down = true}},
        {.button = {.type = SDL_EVENT_MOUSE_BUTTON_UP, .x = w * .75f, .y = h * .5f,
                    .button = SDL_BUTTON_LEFT}},
        {.key = {.type = SDL_EVENT_KEY_DOWN, .key = SDLK_M}},
        {.type = SDL_EVENT_QUIT}
    };
    actions[0].button.windowID = actions[1].button.windowID = actions[2].key.windowID =
        SDL_GetWindowID(e->window);
    for (size_t i = 0; i < sizeof actions / sizeof *actions; ++i)
        if (!SDL_PushEvent(&actions[i])) return false;
    SDL_Event ev;
    while (!e->done)
        if (!SDL_WaitEventTimeout(&ev, 1000) || !event(e, &ev)) return false;
    if (e->page != 1 || !e->marked || sk_panel_last(e->panel, &area, &mode) != SK_OK ||
        mode != SK_UI || area.width != (uint32_t)chart_size(e) / 24) return false;
    SDL_Event touch[] = {
        {.tfinger = {.type = SDL_EVENT_FINGER_DOWN, .fingerID = 1, .x = .25f, .y = .5f}},
        {.tfinger = {.type = SDL_EVENT_FINGER_DOWN, .fingerID = 2, .x = .50f, .y = .5f}},
        {.tfinger = {.type = SDL_EVENT_FINGER_MOTION, .fingerID = 2, .x = .75f, .y = .5f}},
        {.tfinger = {.type = SDL_EVENT_FINGER_UP, .fingerID = 2, .x = .75f, .y = .5f}},
        {.tfinger = {.type = SDL_EVENT_FINGER_UP, .fingerID = 1, .x = .25f, .y = .5f}},
        {.tfinger = {.type = SDL_EVENT_FINGER_DOWN, .fingerID = 1, .x = .50f, .y = .5f}},
        {.tfinger = {.type = SDL_EVENT_FINGER_MOTION, .fingerID = 1, .x = .75f, .y = .5f}},
        {.tfinger = {.type = SDL_EVENT_FINGER_UP, .fingerID = 1, .x = .75f, .y = .5f}}
    };
    for (size_t i = 0; i < sizeof touch / sizeof *touch; ++i) {
        touch[i].tfinger.windowID = SDL_GetWindowID(e->window);
        if (!event(e, &touch[i])) return false;
    }
    if (e->page != 1 || e->zoom <= 100 || e->pan_x >= 0 || e->pan_y) return false;
    if (!key(e, SDLK_LEFT) || !key(e, SDLK_PLUS) || !key(e, SDLK_R) || !key(e, SDLK_D) ||
        e->page != 0 || e->zoom != 125 || e->turn != 90 || !e->dither) return false;
    if (!key(e, SDLK_RETURN) || sk_panel_last(e->panel, &area, &mode) != SK_OK ||
        mode != SK_CLEAN || memcmp(sk_panel_pixels(e->panel), sk_pixels(e->surface),
                                   (size_t)e->w * e->h)) return false;
    return true;
}

static bool run(emulator *e)
{
    e->surface = sk_create(e->w, e->h, e->interval);
    e->panel = sk_panel_create(e->w, e->h, e->ghost);
    e->input = sk_input_create(NULL);
    if (!e->surface || !e->panel || !e->input) return false;
    int size = e->w > e->h ? e->w : e->h;
    int scale = size > 800 ? 800 : size;
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | (e->test || e->snapshot ? SDL_WINDOW_HIDDEN : 0);
    if (!SDL_CreateWindowAndRenderer("KindleSakuraKit", e->w * scale / size, e->h * scale / size,
                                     flags, &e->window, &e->renderer)) return false;
    if (!SDL_SetRenderLogicalPresentation(e->renderer, e->w, e->h,
                                          SDL_LOGICAL_PRESENTATION_LETTERBOX)) return false;
    e->texture = SDL_CreateTexture(e->renderer, SDL_PIXELFORMAT_RGBA32,
                                   SDL_TEXTUREACCESS_STREAMING, e->w, e->h);
    if (!e->texture || !turn_page(e, 0)) return false;
    if (e->snapshot) return save(e, e->capture);
    if (e->test && !self_test(e)) return false;
    while (!e->done) {
        uint32_t delay = sk_input_timeout(e->input, SDL_GetTicks());
        SDL_Event ev;
        if (SDL_WaitEventTimeout(&ev, delay == UINT32_MAX ? -1 : (int)delay)) {
            if (!event(e, &ev)) return false;
        } else if (delay == UINT32_MAX || !gesture(e, SK_INPUT_TICK, 0, 0, 0)) return false;
    }
    return !e->capture || save(e, e->capture);
}

static bool number(const char *s, char sep, unsigned limit, unsigned *n)
{
    if (*s < '0' || *s > '9') return false;
    char *end;
    unsigned long value = strtoul(s, &end, 10);
    if (*end != sep || value > limit) return false;
    *n = (unsigned)value;
    return true;
}

static bool options(emulator *e, int argc, char **argv)
{
    for (int i = 1; i < argc; ++i) {
        const char *name = argv[i];
        if (!strcmp(name, "--self-test")) {
            e->test = true;
            continue;
        }
        if (++i == argc) return false;
        if (!strcmp(name, "--size")) {
            unsigned w, h;
            if (!number(argv[i], 'x', 4096, &w) || w < 128 ||
                !number(strchr(argv[i], 'x') + 1, 0, 4096, &h) || h < 128) return false;
            e->w = (int)w;
            e->h = (int)h;
        } else if (!strcmp(name, "--ghost")) {
            if (!number(argv[i], 0, 100, &e->ghost)) return false;
        } else if (!strcmp(name, "--interval")) {
            if (!number(argv[i], 0, 10000, &e->interval)) return false;
        } else if (!strcmp(name, "--pgm")) {
            if (e->pgm) return false;
            e->pgm = argv[i];
        } else if (!strcmp(name, "--capture") || !strcmp(name, "--snapshot")) {
            if (e->capture) return false;
            e->snapshot = !strcmp(name, "--snapshot");
            e->capture = argv[i];
        } else return false;
    }
    return !(e->test && (e->snapshot || e->pgm));
}

int main(int argc, char **argv)
{
    emulator e = {.w = 1272, .h = 1696, .interval = 6};
    if (!options(&e, argc, argv)) {
        fputs("sakura-emu [--size WxH] [--ghost 0..100] [--interval 0..10000] "
              "[--pgm page.pgm] [--capture image.pgm | --snapshot image.pgm] [--self-test]\n", stderr);
        return 2;
    }
    if (e.pgm && !load_page(&e)) {
        fprintf(stderr, "Cannot read %s as a single 8-bit P5 image of up to 16 MiB.\n", e.pgm);
        free(e.loaded);
        return 1;
    }
    bool ok = SDL_Init(SDL_INIT_VIDEO) && run(&e);
    free(e.loaded);
    if (!ok) fprintf(stderr, "Emulator failed. SDL reports: %s\n", SDL_GetError());
    sk_input_destroy(e.input);
    sk_panel_destroy(e.panel);
    sk_destroy(e.surface);
    SDL_DestroyTexture(e.texture);
    SDL_DestroyRenderer(e.renderer);
    SDL_DestroyWindow(e.window);
    SDL_Quit();
    return ok ? 0 : 1;
}
