// SPDX-License-Identifier: GPL-3.0-only
#include "sk_device.h"
#include "sk_input.h"
#include "sk_panel.h"
#include "sk_raster.h"
#include <SDL3/SDL.h>
#include <ctype.h>
#include <inttypes.h>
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
    bool marked, dither, dragging, done, test, snapshot, overlay;
    const char *capture, *pgm, *replay;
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

static void overlay_color(int mode, uint8_t *r, uint8_t *g, uint8_t *b)
{
    if (mode == SK_CLEAN) {
        *r = 220; *g = 40; *b = 40;
    } else if (mode == SK_PAGE) {
        *r = 40; *g = 100; *b = 220;
    } else {
        *r = 30; *g = 160; *b = 70;
    }
}

static bool sync_texture(emulator *e, const sk_rect *dirty, int mode, bool full)
{
    SDL_Rect rect = full ? (SDL_Rect){0, 0, e->w, e->h}
                         : (SDL_Rect){(int)dirty->x, (int)dirty->y,
                                      (int)dirty->width, (int)dirty->height};
    void *dst;
    int pitch;
    if (!SDL_LockTexture(e->texture, &rect, &dst, &pitch)) return false;
    for (int y = 0; y < rect.h; ++y) {
        const uint8_t *row = sk_panel_pixels(e->panel) + (size_t)(rect.y + y) * (size_t)e->w + (size_t)rect.x;
        uint8_t *out = (uint8_t *)dst + (size_t)y * (size_t)pitch;
        for (int x = 0; x < rect.w; ++x) {
            out[0] = out[1] = out[2] = row[x];
            out[3] = 255;
            out += 4;
        }
    }
    if (e->overlay && dirty->width && dirty->height) {
        uint8_t r, g, b;
        overlay_color(mode, &r, &g, &b);
        int x0 = (int)dirty->x - rect.x;
        int y0 = (int)dirty->y - rect.y;
        int x1 = x0 + (int)dirty->width;
        int y1 = y0 + (int)dirty->height;
        int thick = 2;
        for (int y = y0; y < y1; ++y) {
            if (y < 0 || y >= rect.h) continue;
            bool horiz = y < y0 + thick || y >= y1 - thick;
            uint8_t *out = (uint8_t *)dst + (size_t)y * (size_t)pitch;
            for (int x = x0; x < x1; ++x) {
                if (x < 0 || x >= rect.w) continue;
                if (horiz || x < x0 + thick || x >= x1 - thick) {
                    uint8_t *p = out + (size_t)x * 4;
                    p[0] = r; p[1] = g; p[2] = b; p[3] = 255;
                }
            }
        }
    }
    SDL_UnlockTexture(e->texture);
    return true;
}

static bool refresh_overlay(emulator *e)
{
    sk_rect area = {0};
    int mode = SK_UI;
    if (sk_panel_last(e->panel, &area, &mode) == SK_IDLE) return true;
    return sync_texture(e, &area, mode, true) && redraw(e);
}

static bool present(emulator *e, int intent)
{
    if (sk_panel_present(e->panel, e->surface, intent) != SK_OK) return false;
    sk_rect area;
    int mode;
    if (sk_panel_last(e->panel, &area, &mode) != SK_OK) return false;
    if (!sync_texture(e, &area, mode, e->overlay)) return false;

    char status[160];
    snprintf(status, sizeof status, "KindleSakuraKit | %dx%d | %d/%d | %s %ux%u | %d%% | ghost %u%%",
             e->w, e->h, e->page + 1, e->pgm ? 1 : 3, mode == SK_CLEAN ? "CLEAN" : mode == SK_PAGE ? "PAGE" : "UI",
             area.width, area.height, e->zoom, e->ghost);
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

static bool gesture_at(emulator *e, int action, uint64_t id, int x, int y, uint64_t ms)
{
    sk_gesture g;
    int status = sk_input_feed(e->input, action, id, clamp(x, e->w - 1), clamp(y, e->h - 1),
                               ms, &g);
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

static bool gesture(emulator *e, int action, uint64_t id, int x, int y)
{
    return gesture_at(e, action, id, x, y, SDL_GetTicks());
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
    case SDLK_O:
        e->overlay = !e->overlay;
        return refresh_overlay(e);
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

static bool replay_key(emulator *e, const char *name)
{
    if (!strcmp(name, "LEFT")) return key(e, SDLK_LEFT);
    if (!strcmp(name, "RIGHT")) return key(e, SDLK_RIGHT);
    if (!strcmp(name, "SPACE")) return key(e, SDLK_SPACE);
    if (!strcmp(name, "RETURN")) return key(e, SDLK_RETURN);
    if (!strcmp(name, "PLUS")) return key(e, SDLK_PLUS);
    if (!strcmp(name, "MINUS")) return key(e, SDLK_MINUS);
    if (!strcmp(name, "0")) return key(e, SDLK_0);
    if (!strcmp(name, "R")) return key(e, SDLK_R);
    if (!strcmp(name, "D")) return key(e, SDLK_D);
    if (!strcmp(name, "M")) return key(e, SDLK_M);
    if (!strcmp(name, "O")) return key(e, SDLK_O);
    return false;
}

static bool run_replay(emulator *e)
{
    FILE *f = fopen(e->replay, "r");
    if (!f) {
        fprintf(stderr, "Cannot open replay trace %s\n", e->replay);
        return false;
    }
    char line[256];
    unsigned lineno = 0;
    bool ok = true;
    while (ok && fgets(line, sizeof line, f)) {
        ++lineno;
        size_t len = strlen(line);
        if (len == sizeof line - 1 && line[len - 1] != '\n') {
            ok = false;
            break;
        }
        char *p = line;
        while (*p && isspace((unsigned char)*p)) ++p;
        if (!*p || *p == '#') continue;
        char cmd[16];
        int used = 0;
        if (sscanf(p, "%15s%n", cmd, &used) != 1) {
            ok = false;
            break;
        }
        const char *rest = p + used;
        char extra;
        if (!strcmp(cmd, "DOWN") || !strcmp(cmd, "MOVE") || !strcmp(cmd, "UP")) {
            uint64_t id = 0, ms = 0;
            int x = 0, y = 0;
            if (sscanf(rest, "%" SCNu64 " %d %d %" SCNu64 " %c", &id, &x, &y, &ms, &extra) != 4) {
                ok = false;
                break;
            }
            int action = !strcmp(cmd, "DOWN") ? SK_INPUT_DOWN :
                         !strcmp(cmd, "MOVE") ? SK_INPUT_MOVE : SK_INPUT_UP;
            ok = gesture_at(e, action, id, x, y, ms);
        } else if (!strcmp(cmd, "TICK") || !strcmp(cmd, "CANCEL")) {
            uint64_t ms = 0;
            if (sscanf(rest, "%" SCNu64 " %c", &ms, &extra) != 1) {
                ok = false;
                break;
            }
            int action = !strcmp(cmd, "TICK") ? SK_INPUT_TICK : SK_INPUT_CANCEL;
            ok = gesture_at(e, action, 0, 0, 0, ms);
        } else if (!strcmp(cmd, "KEY")) {
            char kname[16];
            if (sscanf(rest, "%15s %c", kname, &extra) != 1) {
                ok = false;
                break;
            }
            ok = replay_key(e, kname);
        } else {
            ok = false;
        }
    }
    if (ferror(f)) ok = false;
    fclose(f);
    if (!ok) fprintf(stderr, "Replay failed at line %u of %s\n", lineno, e->replay);
    return ok;
}

static bool run(emulator *e)
{
    e->surface = sk_create(e->w, e->h, e->interval);
    e->panel = sk_panel_create(e->w, e->h, e->ghost);
    e->input = sk_input_create(NULL);
    if (!e->surface || !e->panel || !e->input) return false;
    int size = e->w > e->h ? e->w : e->h;
    int scale = size > 800 ? 800 : size;
    SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE |
                            (e->test || e->snapshot || e->replay ? SDL_WINDOW_HIDDEN : 0);
    if (!SDL_CreateWindowAndRenderer("KindleSakuraKit", e->w * scale / size, e->h * scale / size,
                                     flags, &e->window, &e->renderer)) return false;
    if (!SDL_SetRenderLogicalPresentation(e->renderer, e->w, e->h,
                                          SDL_LOGICAL_PRESENTATION_LETTERBOX)) return false;
    e->texture = SDL_CreateTexture(e->renderer, SDL_PIXELFORMAT_RGBA32,
                                   SDL_TEXTUREACCESS_STREAMING, e->w, e->h);
    if (!e->texture || !turn_page(e, 0)) return false;
    if (e->snapshot) return save(e, e->capture);
    if (e->replay) return run_replay(e) && (!e->capture || save(e, e->capture));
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
        if (!strcmp(name, "--overlay")) {
            e->overlay = true;
            continue;
        }
        if (++i == argc) return false;
        if (!strcmp(name, "--profile")) {
            const sk_device_profile *dp = sk_device_find(argv[i]);
            if (!dp) return false;
            e->w = (int)dp->width;
            e->h = (int)dp->height;
            e->interval = dp->default_interval;
        } else if (!strcmp(name, "--size")) {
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
        } else if (!strcmp(name, "--replay")) {
            if (e->replay) return false;
            e->replay = argv[i];
        } else if (!strcmp(name, "--capture") || !strcmp(name, "--snapshot")) {
            if (e->capture) return false;
            e->snapshot = !strcmp(name, "--snapshot");
            e->capture = argv[i];
        } else return false;
    }
    return !(e->test && (e->snapshot || e->pgm || e->replay)) &&
           !(e->replay && e->snapshot);
}

int main(int argc, char **argv)
{
    emulator e = {.w = 1272, .h = 1696, .interval = 6};
    if (!options(&e, argc, argv)) {
        fputs("sakura-emu [--profile ID] [--size WxH] [--ghost 0..100] [--interval 0..10000] "
              "[--overlay] [--pgm page.pgm] [--replay trace.txt] "
              "[--capture image.pgm | --snapshot image.pgm] [--self-test]\n", stderr);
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
