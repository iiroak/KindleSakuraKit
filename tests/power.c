// SPDX-License-Identifier: GPL-3.0-only
#define _POSIX_C_SOURCE 200809L
#include "sk_power.h"

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>

typedef struct {
    int suspended;
    int resumed;
    int faults;
    int last_code;
} power_log;

static void on_suspend(void *user) { ++((power_log *)user)->suspended; }
static void on_resume(void *user) { ++((power_log *)user)->resumed; }
static void on_fault(void *user, int code)
{
    power_log *l = user;
    ++l->faults;
    l->last_code = code;
}

static void write_file(const char *path, const char *content)
{
    FILE *f = fopen(path, "w");
    assert(f);
    assert(fputs(content, f) >= 0);
    assert(fclose(f) == 0);
}

static void test_sysfs(void)
{
    char tmpl[] = "/tmp/sk-sysfs-XXXXXX";
    char *root = mkdtemp(tmpl);
    assert(root);
    char p[256];
    snprintf(p, sizeof p, "%s/power_supply", root); assert(mkdir(p, 0700) == 0);
    snprintf(p, sizeof p, "%s/power_supply/bd71827_bat", root); assert(mkdir(p, 0700) == 0);
    snprintf(p, sizeof p, "%s/backlight", root); assert(mkdir(p, 0700) == 0);
    snprintf(p, sizeof p, "%s/backlight/fp9967-bl0", root); assert(mkdir(p, 0700) == 0);
    snprintf(p, sizeof p, "%s/backlight/fp9967-bl1", root); assert(mkdir(p, 0700) == 0);
    snprintf(p, sizeof p, "%s/thermal", root); assert(mkdir(p, 0700) == 0);
    snprintf(p, sizeof p, "%s/thermal/thermal_zone0", root); assert(mkdir(p, 0700) == 0);
    snprintf(p, sizeof p, "%s/thermal/thermal_zone1", root); assert(mkdir(p, 0700) == 0);

    snprintf(p, sizeof p, "%s/power_supply/bd71827_bat/type", root); write_file(p, "Battery\n");
    snprintf(p, sizeof p, "%s/power_supply/bd71827_bat/capacity", root); write_file(p, "9\n");
    snprintf(p, sizeof p, "%s/power_supply/bd71827_bat/status", root); write_file(p, "Discharging\n");
    snprintf(p, sizeof p, "%s/power_supply/bd71827_bat/present", root); write_file(p, "1\n");
    snprintf(p, sizeof p, "%s/backlight/fp9967-bl0/max_brightness", root); write_file(p, "2047\n");
    snprintf(p, sizeof p, "%s/backlight/fp9967-bl0/brightness", root); write_file(p, "1024\n");
    snprintf(p, sizeof p, "%s/backlight/fp9967-bl1/max_brightness", root); write_file(p, "2047\n");
    snprintf(p, sizeof p, "%s/backlight/fp9967-bl1/brightness", root); write_file(p, "512\n");
    snprintf(p, sizeof p, "%s/thermal/thermal_zone0/temp", root); write_file(p, "27400\n");
    snprintf(p, sizeof p, "%s/thermal/thermal_zone1/temp", root); write_file(p, "28000\n");

    power_log log = {0};
    sk_power_callbacks cbs = {on_suspend, on_resume, on_fault, &log};
    sk_power *pw = sk_power_create_sysfs(root, &cbs);
    assert(pw);
    assert(sk_power_sim_set_battery(pw, (sk_battery_info){50, 0, 1, 0}) == SK_INVALID);

    sk_battery_info bat;
    assert(sk_power_battery(pw, &bat) == SK_OK);
    assert(bat.percent == 9 && !bat.charging && bat.present && bat.critical);

    sk_thermal_info th;
    assert(sk_power_thermal(pw, &th) == SK_OK);
    assert(th.panel_millic == 27400 && th.battery_millic == 28000);

    sk_frontlight fl;
    assert(sk_power_frontlight_get(pw, &fl) == SK_OK);
    assert(fl.level == 50 && fl.warmth == 25);

    assert(sk_power_suspend(pw) == SK_OK && log.suspended == 1);
    assert(sk_power_frontlight_get(pw, &fl) == SK_OK && fl.level == 0 && fl.warmth == 0);
    assert(sk_power_resume(pw) == SK_OK && log.resumed == 1);
    assert(sk_power_frontlight_get(pw, &fl) == SK_OK && fl.level == 50 && fl.warmth == 25);

    assert(sk_power_frontlight_set(pw, (sk_frontlight){80, 10}) == SK_OK);
    assert(sk_power_frontlight_get(pw, &fl) == SK_OK && fl.level == 80 && fl.warmth == 10);

    sk_power_destroy(pw);

    /* Remove temp tree */
    const char *files[] = {
        "power_supply/bd71827_bat/type", "power_supply/bd71827_bat/capacity",
        "power_supply/bd71827_bat/status", "power_supply/bd71827_bat/present",
        "backlight/fp9967-bl0/max_brightness", "backlight/fp9967-bl0/brightness",
        "backlight/fp9967-bl1/max_brightness", "backlight/fp9967-bl1/brightness",
        "thermal/thermal_zone0/temp", "thermal/thermal_zone1/temp"
    };
    const char *dirs[] = {
        "power_supply/bd71827_bat", "power_supply",
        "backlight/fp9967-bl0", "backlight/fp9967-bl1", "backlight",
        "thermal/thermal_zone0", "thermal/thermal_zone1", "thermal"
    };
    for (size_t i = 0; i < sizeof files / sizeof files[0]; ++i) {
        snprintf(p, sizeof p, "%s/%s", root, files[i]);
        assert(unlink(p) == 0);
    }
    for (size_t i = 0; i < sizeof dirs / sizeof dirs[0]; ++i) {
        snprintf(p, sizeof p, "%s/%s", root, dirs[i]);
        assert(rmdir(p) == 0);
    }
    assert(rmdir(root) == 0);
}

int main(void)
{
    power_log log = {0};
    sk_power_callbacks cbs = {on_suspend, on_resume, on_fault, &log};
    sk_power *p = sk_power_create_sim(&cbs);
    assert(p);
    assert(sk_power_state(p) == SK_POWER_ACTIVE);

    sk_battery_info bat;
    sk_thermal_info th;
    sk_frontlight fl;
    assert(sk_power_battery(p, &bat) == SK_OK && bat.present && bat.percent == 85);
    assert(sk_power_thermal(p, &th) == SK_OK && th.panel_millic == 24000);
    assert(sk_power_frontlight_set(p, (sk_frontlight){101, 0}) == SK_INVALID);
    assert(sk_power_frontlight_set(p, (sk_frontlight){60, 40}) == SK_OK);

    assert(sk_power_suspend(p) == SK_OK);
    assert(sk_power_suspend(p) == SK_IDLE);
    assert(sk_power_state(p) == SK_POWER_SUSPENDED && log.suspended == 1);
    assert(sk_power_frontlight_get(p, &fl) == SK_OK && fl.level == 0 && fl.warmth == 0);

    assert(sk_power_resume(p) == SK_OK);
    assert(sk_power_resume(p) == SK_IDLE);
    assert(sk_power_state(p) == SK_POWER_ACTIVE && log.resumed == 1);
    assert(sk_power_frontlight_get(p, &fl) == SK_OK && fl.level == 60 && fl.warmth == 40);

    assert(sk_power_sim_set_battery(p, (sk_battery_info){5, 0, 1, 1}) == SK_OK);
    assert(sk_power_battery(p, &bat) == SK_OK && bat.critical && bat.percent == 5);
    assert(sk_power_sim_set_thermal(p, (sk_thermal_info){45000, 41000}) == SK_OK);
    assert(sk_power_thermal(p, &th) == SK_OK && th.panel_millic == 45000);

    assert(sk_power_sim_inject_fault(p, -7) == SK_OK);
    assert(sk_power_state(p) == SK_POWER_FAULT && log.faults == 1 && log.last_code == -7);
    assert(sk_power_suspend(p) == SK_BACKEND);
    assert(sk_power_recover(p) == SK_OK);
    assert(sk_power_state(p) == SK_POWER_ACTIVE);
    assert(sk_power_recover(p) == SK_IDLE);

    sk_power_destroy(p);
    test_sysfs();
    puts("power tests passed");
    return 0;
}
