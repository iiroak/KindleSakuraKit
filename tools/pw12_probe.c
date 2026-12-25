// SPDX-License-Identifier: GPL-3.0-only
#define _POSIX_C_SOURCE 200809L
#include "sk_power.h"
#include "sk_touch.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static uint64_t now_ms(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0;
    return (uint64_t)ts.tv_sec * 1000u + (uint64_t)(ts.tv_nsec / 1000000L);
}

static const char *gesture_name(int type)
{
    switch (type) {
    case SK_GESTURE_TAP: return "TAP";
    case SK_GESTURE_HOLD: return "HOLD";
    case SK_GESTURE_PAN: return "PAN";
    case SK_GESTURE_SWIPE: return "SWIPE";
    case SK_GESTURE_PAN_END: return "PAN_END";
    case SK_GESTURE_PINCH: return "PINCH";
    case SK_GESTURE_PINCH_END: return "PINCH_END";
    case SK_GESTURE_CANCEL: return "CANCEL";
    default: return "NONE";
    }
}

int main(int argc, char **argv)
{
    uint32_t wait_ms = 0;
    int wait_final = 0;
    int emit_ready = 0;
    for (int i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--wait-gesture") && i + 1 < argc) {
            wait_ms = (uint32_t)strtoul(argv[++i], NULL, 10);
        } else if (!strcmp(argv[i], "--final")) {
            wait_final = 1;
        } else if (!strcmp(argv[i], "--ready")) {
            emit_ready = 1;
        } else {
            fputs("sk-pw12-probe [--wait-gesture MS] [--final] [--ready]\n", stderr);
            return 2;
        }
    }

    sk_power *pw = sk_power_create_sysfs(NULL, NULL);
    sk_touch *touch = sk_touch_open(NULL, 1272, 1696);
    sk_battery_info bat = {0};
    sk_thermal_info th = {0};
    sk_frontlight fl = {0};
    sk_touch_info ti = {0};
    int ok_bat = pw && sk_power_battery(pw, &bat) == SK_OK;
    int ok_th = pw && sk_power_thermal(pw, &th) == SK_OK;
    int ok_fl = pw && sk_power_frontlight_get(pw, &fl) == SK_OK;
    int ok_touch = touch && sk_touch_info_get(touch, &ti) == SK_OK;

    printf("{\"power_ok\":%s,\"battery\":{\"ok\":%s,\"percent\":%u,\"charging\":%d,\"present\":%d,\"critical\":%d},"
           "\"thermal\":{\"ok\":%s,\"panel_millic\":%d,\"battery_millic\":%d},"
           "\"frontlight\":{\"ok\":%s,\"level\":%u,\"warmth\":%u},"
           "\"touch\":{\"ok\":%s,\"path\":\"%s\",\"name\":\"%s\",\"min_x\":%d,\"max_x\":%d,\"min_y\":%d,\"max_y\":%d}",
           pw ? "true" : "false",
           ok_bat ? "true" : "false", bat.percent, bat.charging, bat.present, bat.critical,
           ok_th ? "true" : "false", th.panel_millic, th.battery_millic,
           ok_fl ? "true" : "false", fl.level, fl.warmth,
           ok_touch ? "true" : "false", ti.path, ti.name, ti.min_x, ti.max_x, ti.min_y, ti.max_y);

    if (wait_ms && touch) {
        sk_input *inp = sk_input_create(NULL);
        sk_gesture g = {0};
        if (emit_ready) {
            fputs("READY\n", stderr);
            fflush(stderr);
        }
        uint64_t t0 = now_ms();
        uint64_t end = t0 + wait_ms;
        int rc = SK_IDLE;
        while (inp) {
            uint64_t cur = now_ms();
            if (cur >= end) break;
            rc = sk_touch_poll(touch, inp, (uint32_t)(end - cur), &g);
            if (rc != SK_OK) break;
            if (!wait_final || (g.type != SK_GESTURE_PAN && g.type != SK_GESTURE_PINCH)) break;
        }
        uint64_t elapsed = now_ms() - t0;
        printf(",\"gesture\":{\"status\":%d,\"type\":\"%s\",\"x\":%d,\"y\":%d,"
               "\"dx\":%d,\"dy\":%d,\"scale_milli\":%u,\"elapsed_ms\":%llu}",
               rc, gesture_name(g.type), g.x, g.y, g.dx, g.dy, g.scale_milli,
               (unsigned long long)elapsed);
        sk_input_destroy(inp);
    }
    puts("}");
    sk_touch_close(touch);
    sk_power_destroy(pw);
    return (pw && touch) ? 0 : 1;
}
