// SPDX-License-Identifier: GPL-3.0-only
#include "sk_power.h"

#include <stdlib.h>

struct sk_power {
    int state;
    sk_battery_info battery;
    sk_thermal_info thermal;
    sk_frontlight light;
    sk_frontlight saved_light;
    sk_power_callbacks cbs;
};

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
    *out = p->battery;
    return SK_OK;
}

int sk_power_thermal(const sk_power *p, sk_thermal_info *out)
{
    if (!p || !out) return SK_INVALID;
    *out = p->thermal;
    return SK_OK;
}

int sk_power_frontlight_get(const sk_power *p, sk_frontlight *out)
{
    if (!p || !out) return SK_INVALID;
    *out = p->light;
    return SK_OK;
}

int sk_power_frontlight_set(sk_power *p, sk_frontlight fl)
{
    if (!p || fl.level > 100 || fl.warmth > 100) return SK_INVALID;
    if (p->state == SK_POWER_SUSPENDED) {
        p->saved_light = fl;
        return SK_IDLE;
    }
    p->light = fl;
    return SK_OK;
}

int sk_power_suspend(sk_power *p)
{
    if (!p) return SK_INVALID;
    if (p->state == SK_POWER_SUSPENDED) return SK_IDLE;
    if (p->state == SK_POWER_FAULT) return SK_BACKEND;
    p->saved_light = p->light;
    p->light = (sk_frontlight){0, 0};
    p->state = SK_POWER_SUSPENDED;
    if (p->cbs.on_suspend) p->cbs.on_suspend(p->cbs.user);
    return SK_OK;
}

int sk_power_resume(sk_power *p)
{
    if (!p) return SK_INVALID;
    if (p->state != SK_POWER_SUSPENDED) return SK_IDLE;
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
    if (!p || info.percent > 100) return SK_INVALID;
    p->battery = info;
    return SK_OK;
}

int sk_power_sim_set_thermal(sk_power *p, sk_thermal_info info)
{
    if (!p) return SK_INVALID;
    p->thermal = info;
    return SK_OK;
}

int sk_power_sim_inject_fault(sk_power *p, int code)
{
    if (!p) return SK_INVALID;
    if (p->state != SK_POWER_SUSPENDED) p->saved_light = p->light;
    p->state = SK_POWER_FAULT;
    if (p->cbs.on_fault) p->cbs.on_fault(p->cbs.user, code);
    return SK_OK;
}
