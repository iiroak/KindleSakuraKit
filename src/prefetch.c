// SPDX-License-Identifier: GPL-3.0-only
#include "sk_prefetch.h"

#include <stdlib.h>

enum { SK_PREFETCH_MAX_CAP = 1024u };

typedef struct prefetch_job {
    uint64_t id;
    uint32_t page;
    int priority;
    uint8_t active;
} prefetch_job;

struct sk_prefetch {
    size_t capacity;
    uint64_t generation;
    uint64_t next_seq;
    prefetch_job jobs[];
};

static uint64_t make_id(uint64_t gen, uint64_t seq)
{
    return ((gen & 0xFFFFFFFFu) << 32) | (seq & 0xFFFFFFFFu);
}

static uint64_t id_gen(uint64_t id)
{
    return id >> 32;
}

sk_prefetch *sk_prefetch_create(size_t capacity)
{
    if (!capacity || capacity > SK_PREFETCH_MAX_CAP) return NULL;
    sk_prefetch *pf = calloc(1, sizeof(*pf) + capacity * sizeof(prefetch_job));
    if (!pf) return NULL;
    pf->capacity = capacity;
    pf->generation = 1;
    pf->next_seq = 1;
    return pf;
}

void sk_prefetch_destroy(sk_prefetch *pf)
{
    free(pf);
}

uint64_t sk_prefetch_enqueue(sk_prefetch *pf, uint32_t page, int priority)
{
    if (!pf) return 0;
    for (size_t i = 0; i < pf->capacity; ++i) {
        if (pf->jobs[i].active && pf->jobs[i].page == page) {
            if (priority > pf->jobs[i].priority) pf->jobs[i].priority = priority;
            return pf->jobs[i].id;
        }
    }
    for (size_t i = 0; i < pf->capacity; ++i) {
        if (!pf->jobs[i].active) {
            if (!pf->next_seq || pf->next_seq > 0xFFFFFFFFu) pf->next_seq = 1;
            uint64_t id = make_id(pf->generation, pf->next_seq++);
            pf->jobs[i] = (prefetch_job){.id = id, .page = page, .priority = priority, .active = 1};
            return id;
        }
    }
    return 0;
}

int sk_prefetch_next(sk_prefetch *pf, uint64_t *job_id, uint32_t *page)
{
    if (!pf || !job_id || !page) return SK_INVALID;
    size_t best = pf->capacity;
    for (size_t i = 0; i < pf->capacity; ++i) {
        if (!pf->jobs[i].active) continue;
        if (id_gen(pf->jobs[i].id) != pf->generation) {
            pf->jobs[i].active = 0;
            continue;
        }
        if (best == pf->capacity || pf->jobs[i].priority > pf->jobs[best].priority ||
            (pf->jobs[i].priority == pf->jobs[best].priority && pf->jobs[i].id < pf->jobs[best].id)) {
            best = i;
        }
    }
    if (best == pf->capacity) return SK_IDLE;
    *job_id = pf->jobs[best].id;
    *page = pf->jobs[best].page;
    pf->jobs[best].active = 0;
    return SK_OK;
}

int sk_prefetch_cancel(sk_prefetch *pf, uint64_t job_id)
{
    if (!pf || !job_id) return SK_INVALID;
    for (size_t i = 0; i < pf->capacity; ++i) {
        if (pf->jobs[i].active && pf->jobs[i].id == job_id) {
            pf->jobs[i].active = 0;
            return SK_OK;
        }
    }
    return SK_IDLE;
}

void sk_prefetch_cancel_all(sk_prefetch *pf)
{
    if (!pf) return;
    ++pf->generation;
    if (!pf->generation || pf->generation > 0xFFFFFFFFu) pf->generation = 1;
    pf->next_seq = 1;
    for (size_t i = 0; i < pf->capacity; ++i)
        pf->jobs[i].active = 0;
}

int sk_prefetch_is_cancelled(const sk_prefetch *pf, uint64_t job_id)
{
    if (!pf || !job_id) return 1;
    return id_gen(job_id) != pf->generation;
}

void sk_prefetch_plan(sk_prefetch *pf, uint32_t current_page, uint32_t total_pages, int direction)
{
    if (!pf || !total_pages || current_page >= total_pages) return;
    int dir = direction < 0 ? -1 : 1;
    sk_prefetch_cancel_all(pf);
    int64_t p1 = (int64_t)current_page + dir;
    int64_t p2 = (int64_t)current_page + 2 * dir;
    int64_t prev = (int64_t)current_page - dir;
    if (p1 >= 0 && p1 < (int64_t)total_pages) (void)sk_prefetch_enqueue(pf, (uint32_t)p1, 3);
    if (p2 >= 0 && p2 < (int64_t)total_pages) (void)sk_prefetch_enqueue(pf, (uint32_t)p2, 2);
    if (prev >= 0 && prev < (int64_t)total_pages) (void)sk_prefetch_enqueue(pf, (uint32_t)prev, 1);
}
