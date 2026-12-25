// SPDX-License-Identifier: GPL-3.0-only
#ifndef SK_LOOP_H
#define SK_LOOP_H

#include "sk_input.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sk_loop sk_loop;
typedef void (*sk_timer_fn)(void *user, uint64_t now_ms);
/* Return SK_OK when finished, SK_IDLE to run again, or < 0 on error. */
typedef int (*sk_task_fn)(void *user, uint64_t now_ms);

/* Cooperative, zero-polling event loop coordinator (no threads or syscalls). */
sk_loop *sk_loop_create(size_t max_timers, size_t max_tasks);
void sk_loop_destroy(sk_loop *loop);

/* Returns non-zero timer ID, or 0 if full or invalid. */
uint64_t sk_loop_timer_add(sk_loop *loop, uint64_t now_ms, uint32_t delay_ms,
                           uint32_t repeat_ms, sk_timer_fn cb, void *user);
int sk_loop_timer_cancel(sk_loop *loop, uint64_t id);

/* Returns non-zero task ID, or 0 if full or invalid. */
uint64_t sk_loop_task_add(sk_loop *loop, sk_task_fn step, void *user);
int sk_loop_task_cancel(sk_loop *loop, uint64_t id);

/* Milliseconds to sleep until next timer/input deadline, 0 if work is ready,
 * or UINT32_MAX when completely idle. input may be NULL. */
uint32_t sk_loop_timeout(const sk_loop *loop, const sk_input *input, uint64_t now_ms);

/* Runs all due timers (re-arming repeating ones) and at most one task step.
 * Returns SK_OK if any timer/task ran, SK_IDLE if nothing was due, or < 0 on error. */
int sk_loop_step(sk_loop *loop, uint64_t now_ms);

#ifdef __cplusplus
}
#endif
#endif
