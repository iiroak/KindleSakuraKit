// SPDX-License-Identifier: GPL-3.0-only
#include "sk_loop.h"

#include <stdlib.h>

enum { SK_LOOP_MAX_ITEMS = 1024 };

typedef struct timer_slot {
    uint64_t id;
    uint64_t due_ms;
    uint32_t repeat_ms;
    sk_timer_fn cb;
    void *user;
    uint8_t active;
} timer_slot;

typedef struct task_slot {
    uint64_t id;
    sk_task_fn step;
    void *user;
    uint8_t active;
} task_slot;

struct sk_loop {
    size_t max_timers;
    size_t max_tasks;
    uint64_t next_id;
    timer_slot *timers;
    task_slot *tasks;
};

static uint64_t add_sat(uint64_t a, uint32_t b)
{
    return a > UINT64_MAX - b ? UINT64_MAX : a + b;
}

sk_loop *sk_loop_create(size_t max_timers, size_t max_tasks)
{
    if (max_timers > SK_LOOP_MAX_ITEMS || max_tasks > SK_LOOP_MAX_ITEMS) return NULL;
    if (!max_timers && !max_tasks) return NULL;
    sk_loop *loop = calloc(1, sizeof(*loop));
    if (!loop) return NULL;
    loop->max_timers = max_timers;
    loop->max_tasks = max_tasks;
    loop->next_id = 1;
    if (max_timers) {
        loop->timers = calloc(max_timers, sizeof(*loop->timers));
        if (!loop->timers) {
            free(loop);
            return NULL;
        }
    }
    if (max_tasks) {
        loop->tasks = calloc(max_tasks, sizeof(*loop->tasks));
        if (!loop->tasks) {
            free(loop->timers);
            free(loop);
            return NULL;
        }
    }
    return loop;
}

void sk_loop_destroy(sk_loop *loop)
{
    if (!loop) return;
    free(loop->timers);
    free(loop->tasks);
    free(loop);
}

uint64_t sk_loop_timer_add(sk_loop *loop, uint64_t now_ms, uint32_t delay_ms,
                           uint32_t repeat_ms, sk_timer_fn cb, void *user)
{
    if (!loop || !cb) return 0;
    for (size_t i = 0; i < loop->max_timers; ++i) {
        if (!loop->timers[i].active) {
            uint64_t id = loop->next_id++;
            if (!id) id = loop->next_id++;
            loop->timers[i] = (timer_slot){
                .id = id,
                .due_ms = add_sat(now_ms, delay_ms),
                .repeat_ms = repeat_ms,
                .cb = cb,
                .user = user,
                .active = 1,
            };
            return id;
        }
    }
    return 0;
}

int sk_loop_timer_cancel(sk_loop *loop, uint64_t id)
{
    if (!loop || !id) return SK_INVALID;
    for (size_t i = 0; i < loop->max_timers; ++i) {
        if (loop->timers[i].active && loop->timers[i].id == id) {
            loop->timers[i].active = 0;
            loop->timers[i].cb = NULL;
            return SK_OK;
        }
    }
    return SK_IDLE;
}

uint64_t sk_loop_task_add(sk_loop *loop, sk_task_fn step, void *user)
{
    if (!loop || !step) return 0;
    for (size_t i = 0; i < loop->max_tasks; ++i) {
        if (!loop->tasks[i].active) {
            uint64_t id = loop->next_id++;
            if (!id) id = loop->next_id++;
            loop->tasks[i] = (task_slot){
                .id = id,
                .step = step,
                .user = user,
                .active = 1,
            };
            return id;
        }
    }
    return 0;
}

int sk_loop_task_cancel(sk_loop *loop, uint64_t id)
{
    if (!loop || !id) return SK_INVALID;
    for (size_t i = 0; i < loop->max_tasks; ++i) {
        if (loop->tasks[i].active && loop->tasks[i].id == id) {
            loop->tasks[i].active = 0;
            loop->tasks[i].step = NULL;
            return SK_OK;
        }
    }
    return SK_IDLE;
}

uint32_t sk_loop_timeout(const sk_loop *loop, const sk_input *input, uint64_t now_ms)
{
    if (!loop) return input ? sk_input_timeout(input, now_ms) : UINT32_MAX;
    for (size_t i = 0; i < loop->max_tasks; ++i) {
        if (loop->tasks[i].active) return 0;
    }
    uint32_t best = input ? sk_input_timeout(input, now_ms) : UINT32_MAX;
    for (size_t i = 0; i < loop->max_timers; ++i) {
        if (!loop->timers[i].active) continue;
        if (loop->timers[i].due_ms <= now_ms) return 0;
        uint64_t diff = loop->timers[i].due_ms - now_ms;
        uint32_t wait = diff >= (uint64_t)(UINT32_MAX - 1) ? (UINT32_MAX - 1) : (uint32_t)diff;
        if (wait < best) best = wait;
    }
    return best;
}

int sk_loop_step(sk_loop *loop, uint64_t now_ms)
{
    if (!loop) return SK_INVALID;
    int ran = 0;
    for (size_t i = 0; i < loop->max_timers; ++i) {
        timer_slot *t = &loop->timers[i];
        if (!t->active || t->due_ms > now_ms) continue;
        uint64_t id = t->id;
        sk_timer_fn cb = t->cb;
        void *user = t->user;
        uint32_t repeat = t->repeat_ms;
        if (repeat) {
            t->due_ms = add_sat(now_ms, repeat);
        } else {
            t->active = 0;
            t->cb = NULL;
        }
        /* Re-check id isn't needed before call; callback may safely cancel self or others. */
        (void)id;
        cb(user, now_ms);
        ran = 1;
    }
    for (size_t i = 0; i < loop->max_tasks; ++i) {
        task_slot *k = &loop->tasks[i];
        if (!k->active) continue;
        uint64_t id = k->id;
        sk_task_fn step = k->step;
        void *user = k->user;
        int rc = step(user, now_ms);
        if (rc != SK_IDLE && k->active && k->id == id) {
            k->active = 0;
            k->step = NULL;
        }
        if (rc < 0) return rc;
        ran = 1;
        break;
    }
    return ran ? SK_OK : SK_IDLE;
}
