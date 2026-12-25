// SPDX-License-Identifier: GPL-3.0-only
#define _POSIX_C_SOURCE 200809L
#include "sk_power.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct sk_power {
    int is_sysfs;
    int state;
    sk_battery_info battery;
    sk_thermal_info thermal;
    sk_frontlight light;
    sk_frontlight saved_light;
    sk_power_callbacks cbs;
    char bat_path[320];
    char bl0_path[320];
    char bl1_path[320];
    char th0_path[320];
    char th1_path[320];
};

static int read_text(const char *dir, const char *file, char *buf, size_t cap)
{
    if (!dir[0]) return 0;
    char path[384];
    int n = snprintf(path, sizeof path, "%s/%s", dir, file);
    if (n < 0 || (size_t)n >= sizeof path) return 0;
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    size_t got = fread(buf, 1, cap - 1, f);
    fclose(f);
    buf[got] = '\0';
    while (got && (buf[got - 1] == '\n' || buf[got - 1] == '\r' || buf[got - 1] == ' '))
        buf[--got] = '\0';
    return got > 0;
}

static int read_i64(const char *dir, const char *file, int64_t *out)
{
    char buf[64];
    if (!read_text(dir, file, buf, sizeof buf)) return 0;
    char *end = NULL;
    long long v = strtoll(buf, &end, 10);
    if (end == buf || *end != '\0') return 0;
    *out = (int64_t)v;
    return 1;
}

static int write_u32(const char *dir, const char *file, uint32_t value)
{
    if (!dir[0]) return 0;
    char path[384];
    int n = snprintf(path, sizeof path, "%s/%s", dir, file);
    if (n < 0 || (size_t)n >= sizeof path) return 0;
    FILE *f = fopen(path, "w");
    if (!f) return 0;
    int ok = fprintf(f, "%u\n", value) > 0;
    return fclose(f) == 0 && ok;
}

static void find_battery_dir(const char *root, char *out, size_t cap)
{
    char candidate[320];
    int n = snprintf(candidate, sizeof candidate, "%s/power_supply/bd71827_bat", root);
    if (n > 0 && (size_t)n < sizeof candidate && (size_t)n < cap) {
        char type[32];
        if (read_text(candidate, "type", type, sizeof type) && !strcmp(type, "Battery")) {
            memcpy(out, candidate, (size_t)n + 1);
            return;
        }
    }
    char dirpath[320];
    n = snprintf(dirpath, sizeof dirpath, "%s/power_supply", root);
    if (n <= 0 || (size_t)n >= sizeof dirpath) return;
    DIR *d = opendir(dirpath);
    if (!d) return;
    struct dirent *ent;
    while ((ent = readdir(d)) != NULL) {
        if (ent->d_name[0] == '.') continue;
        n = snprintf(candidate, sizeof candidate, "%s/%s", dirpath, ent->d_name);
        if (n <= 0 || (size_t)n >= sizeof candidate || (size_t)n >= cap) continue;
        char type[32];
        if (read_text(candidate, "type", type, sizeof type) && !strcmp(type, "Battery")) {
            memcpy(out, candidate, (size_t)n + 1);
            break;
        }
    }
    closedir(d);
}

static int read_bl_percent(const char *dir, uint8_t *out)
{
    int64_t cur = 0, max = 0;
    if (!read_i64(dir, "brightness", &cur) || !read_i64(dir, "max_brightness", &max) ||
        max <= 0 || cur < 0)
        return 0;
    if (cur > max) cur = max;
    *out = (uint8_t)(((uint64_t)cur * 100u + (uint64_t)max / 2u) / (uint64_t)max);
    return 1;
}

static int write_bl_percent(const char *dir, uint8_t percent)
{
    int64_t max = 0;
    if (!read_i64(dir, "max_brightness", &max) || max <= 0) return 0;
    uint32_t raw = (uint32_t)(((uint64_t)percent * (uint64_t)max + 50u) / 100u);
    return write_u32(dir, "brightness", raw);
}

static int path_exists_file(const char *dir, const char *file)
{
    char buf[64];
    return read_text(dir, file, buf, sizeof buf);
}

sk_power *sk_power_create_sim(const sk_power_callbacks *cbs)
{
    sk_power *p = calloc(1, sizeof(*p));
    if (!p) return NULL;
    p->state = SK_POWER_ACTIVE;
    p->battery = (sk_battery_info){.percent = 85, .charging = 0, .present = 1, .critical = 0};
    p->thermal = (sk_thermal_info){.panel_millic = 24000, .battery_millic = 26000};
    p->light = (sk_frontlight){.level = 20, .warmth = 10};
    p->saved_light = p->light;
    if (cbs) p->cbs = *cbs;
    return p;
}

sk_power *sk_power_create_sysfs(const char *sysfs_class_root, const sk_power_callbacks *cbs)
{
    const char *root = (sysfs_class_root && *sysfs_class_root) ? sysfs_class_root : "/sys/class";
    if (strlen(root) >= 240) return NULL;
    sk_power *p = calloc(1, sizeof(*p));
    if (!p) return NULL;
    p->is_sysfs = 1;
    p->state = SK_POWER_ACTIVE;
    if (cbs) p->cbs = *cbs;

    find_battery_dir(root, p->bat_path, sizeof p->bat_path);
    snprintf(p->bl0_path, sizeof p->bl0_path, "%s/backlight/fp9967-bl0", root);
    if (!path_exists_file(p->bl0_path, "max_brightness")) p->bl0_path[0] = '\0';
    snprintf(p->bl1_path, sizeof p->bl1_path, "%s/backlight/fp9967-bl1", root);
    if (!path_exists_file(p->bl1_path, "max_brightness")) p->bl1_path[0] = '\0';
    snprintf(p->th0_path, sizeof p->th0_path, "%s/thermal/thermal_zone0", root);
    if (!path_exists_file(p->th0_path, "temp")) p->th0_path[0] = '\0';
    snprintf(p->th1_path, sizeof p->th1_path, "%s/thermal/thermal_zone1", root);
    if (!path_exists_file(p->th1_path, "temp")) p->th1_path[0] = '\0';

    if (!p->bat_path[0] && !p->bl0_path[0] && !p->th0_path[0]) {
        free(p);
        return NULL;
    }
    (void)sk_power_frontlight_get(p, &p->light);
    p->saved_light = p->light;
    return p;
}

void sk_power_destroy(sk_power *p)
{
    free(p);
}

int sk_power_state(const sk_power *p)
{
    return p ? p->state : SK_INVALID;
}

int sk_power_battery(const sk_power *p, sk_battery_info *out)
{
    if (!p || !out) return SK_INVALID;
    if (!p->is_sysfs) {
        *out = p->battery;
        return SK_OK;
    }
    if (!p->bat_path[0]) return SK_BACKEND;
    int64_t cap = 0, pres = 1;
    char status[32] = {0};
    if (!read_i64(p->bat_path, "capacity", &cap)) return SK_BACKEND;
    (void)read_i64(p->bat_path, "present", &pres);
    (void)read_text(p->bat_path, "status", status, sizeof status);
    if (cap < 0) cap = 0;
    if (cap > 100) cap = 100;
    int charging = !strcmp(status, "Charging") || !strcmp(status, "Full");
    *out = (sk_battery_info){
        .percent = (uint8_t)cap,
        .charging = charging,
        .present = pres != 0,
        .critical = !charging && cap <= 10,
    };
    return SK_OK;
}

int sk_power_thermal(const sk_power *p, sk_thermal_info *out)
{
    if (!p || !out) return SK_INVALID;
    if (!p->is_sysfs) {
        *out = p->thermal;
        return SK_OK;
    }
    int64_t t0 = 0, t1 = 0;
    int ok0 = read_i64(p->th0_path, "temp", &t0);
    int ok1 = read_i64(p->th1_path, "temp", &t1);
    if (!ok0 && !ok1) return SK_BACKEND;
    *out = (sk_thermal_info){
        .panel_millic = ok0 ? (int32_t)t0 : 0,
        .battery_millic = ok1 ? (int32_t)t1 : 0,
    };
    return SK_OK;
}

int sk_power_frontlight_get(const sk_power *p, sk_frontlight *out)
{
    if (!p || !out) return SK_INVALID;
    if (!p->is_sysfs) {
        *out = p->light;
        return SK_OK;
    }
    uint8_t lvl = 0, warm = 0;
    int ok0 = p->bl0_path[0] && read_bl_percent(p->bl0_path, &lvl);
    int ok1 = p->bl1_path[0] && read_bl_percent(p->bl1_path, &warm);
    if (!ok0 && !ok1) return SK_BACKEND;
    *out = (sk_frontlight){.level = ok0 ? lvl : 0, .warmth = ok1 ? warm : 0};
    return SK_OK;
}

int sk_power_frontlight_set(sk_power *p, sk_frontlight fl)
{
    if (!p || fl.level > 100 || fl.warmth > 100) return SK_INVALID;
    if (p->state == SK_POWER_SUSPENDED) {
        p->saved_light = fl;
        return SK_IDLE;
    }
    if (p->is_sysfs) {
        if (p->bl0_path[0] && !write_bl_percent(p->bl0_path, fl.level)) return SK_BACKEND;
        if (p->bl1_path[0] && !write_bl_percent(p->bl1_path, fl.warmth)) return SK_BACKEND;
        if (!p->bl0_path[0] && !p->bl1_path[0]) return SK_BACKEND;
    }
    p->light = fl;
    return SK_OK;
}

int sk_power_suspend(sk_power *p)
{
    if (!p) return SK_INVALID;
    if (p->state == SK_POWER_SUSPENDED) return SK_IDLE;
    if (p->state == SK_POWER_FAULT) return SK_BACKEND;
    if (p->is_sysfs) (void)sk_power_frontlight_get(p, &p->light);
    p->saved_light = p->light;
    if (p->is_sysfs) {
        if (p->bl0_path[0] && !write_bl_percent(p->bl0_path, 0)) return SK_BACKEND;
        if (p->bl1_path[0] && !write_bl_percent(p->bl1_path, 0)) return SK_BACKEND;
    }
    p->light = (sk_frontlight){0, 0};
    p->state = SK_POWER_SUSPENDED;
    if (p->cbs.on_suspend) p->cbs.on_suspend(p->cbs.user);
    return SK_OK;
}

int sk_power_resume(sk_power *p)
{
    if (!p) return SK_INVALID;
    if (p->state != SK_POWER_SUSPENDED) return SK_IDLE;
    if (p->is_sysfs) {
        if (p->bl0_path[0] && !write_bl_percent(p->bl0_path, p->saved_light.level)) return SK_BACKEND;
        if (p->bl1_path[0] && !write_bl_percent(p->bl1_path, p->saved_light.warmth)) return SK_BACKEND;
    }
    p->state = SK_POWER_ACTIVE;
    p->light = p->saved_light;
    if (p->cbs.on_resume) p->cbs.on_resume(p->cbs.user);
    return SK_OK;
}

int sk_power_recover(sk_power *p)
{
    if (!p) return SK_INVALID;
    if (p->state != SK_POWER_FAULT) return SK_IDLE;
    p->state = SK_POWER_ACTIVE;
    p->light = p->saved_light;
    return SK_OK;
}

int sk_power_sim_set_battery(sk_power *p, sk_battery_info info)
{
    if (!p || p->is_sysfs || info.percent > 100) return SK_INVALID;
    p->battery = info;
    return SK_OK;
}

int sk_power_sim_set_thermal(sk_power *p, sk_thermal_info info)
{
    if (!p || p->is_sysfs) return SK_INVALID;
    p->thermal = info;
    return SK_OK;
}

int sk_power_sim_inject_fault(sk_power *p, int code)
{
    if (!p || p->is_sysfs) return SK_INVALID;
    if (p->state != SK_POWER_SUSPENDED) p->saved_light = p->light;
    p->state = SK_POWER_FAULT;
    if (p->cbs.on_fault) p->cbs.on_fault(p->cbs.user, code);
    return SK_OK;
}
