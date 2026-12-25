// SPDX-License-Identifier: GPL-3.0-only
#include "sk_power.h"

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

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
    puts("power tests passed");
    return 0;
}
