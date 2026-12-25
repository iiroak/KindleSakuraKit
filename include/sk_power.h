// SPDX-License-Identifier: GPL-3.0-only
#ifndef SK_POWER_H
#define SK_POWER_H

#include "sakurakit.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    SK_POWER_ACTIVE = 0,
    SK_POWER_IDLE = 1,
    SK_POWER_SUSPENDED = 2,
    SK_POWER_FAULT = 3
};

typedef struct sk_battery_info {
    uint8_t percent;
    int charging;
    int present;
    int critical;
} sk_battery_info;

typedef struct sk_frontlight {
    uint8_t level;
    uint8_t warmth;
} sk_frontlight;

typedef struct sk_thermal_info {
    int32_t panel_millic;
    int32_t battery_millic;
} sk_thermal_info;

typedef struct sk_power_callbacks {
    void (*on_suspend)(void *user);
    void (*on_resume)(void *user);
    void (*on_fault)(void *user, int code);
    void *user;
} sk_power_callbacks;

typedef struct sk_power sk_power;

/* Simulated hardware power abstraction for host testing without a Kindle. */
sk_power *sk_power_create_sim(const sk_power_callbacks *cbs);
/* Linux/Kindle sysfs backend. Pass NULL for sysfs_class_root to use "/sys/class". */
sk_power *sk_power_create_sysfs(const char *sysfs_class_root, const sk_power_callbacks *cbs);
void sk_power_destroy(sk_power *p);

int sk_power_state(const sk_power *p);
int sk_power_battery(const sk_power *p, sk_battery_info *out);
int sk_power_thermal(const sk_power *p, sk_thermal_info *out);
int sk_power_frontlight_get(const sk_power *p, sk_frontlight *out);
int sk_power_frontlight_set(sk_power *p, sk_frontlight fl);

int sk_power_suspend(sk_power *p);
int sk_power_resume(sk_power *p);
int sk_power_recover(sk_power *p);

int sk_power_sim_set_battery(sk_power *p, sk_battery_info info);
int sk_power_sim_set_thermal(sk_power *p, sk_thermal_info info);
int sk_power_sim_inject_fault(sk_power *p, int code);

#ifdef __cplusplus
}
#endif
#endif
