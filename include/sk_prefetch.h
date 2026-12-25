// SPDX-License-Identifier: GPL-3.0-only
#ifndef SK_PREFETCH_H
#define SK_PREFETCH_H

#include "sakurakit.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct sk_prefetch sk_prefetch;

/* Priority queue of page prefetch jobs with generation-based cancellation. */
sk_prefetch *sk_prefetch_create(size_t capacity);
void sk_prefetch_destroy(sk_prefetch *pf);

/* Returns a non-zero job ID, or 0 if full or invalid. Deduplicates by page
 * and raises priority if the queued job had a lower priority. */
uint64_t sk_prefetch_enqueue(sk_prefetch *pf, uint32_t page, int priority);
/* Pops the highest-priority non-cancelled job. Returns SK_IDLE if empty. */
int sk_prefetch_next(sk_prefetch *pf, uint64_t *job_id, uint32_t *page);

int sk_prefetch_cancel(sk_prefetch *pf, uint64_t job_id);
/* Cancels all pending and in-flight jobs by advancing the generation. */
void sk_prefetch_cancel_all(sk_prefetch *pf);
/* Returns 1 if cancelled or stale, 0 if still valid for the current generation. */
int sk_prefetch_is_cancelled(const sk_prefetch *pf, uint64_t job_id);

/* Cancels pages outside the reading window and queues +dir (3), +2*dir (2), -dir (1). */
void sk_prefetch_plan(sk_prefetch *pf, uint32_t current_page, uint32_t total_pages, int direction);

#ifdef __cplusplus
}
#endif
#endif
