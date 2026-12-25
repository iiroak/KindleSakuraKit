// SPDX-License-Identifier: GPL-3.0-only
#include "sk_prefetch.h"

#undef NDEBUG
#include <assert.h>
#include <stdio.h>

int main(void)
{
    assert(sk_prefetch_create(0) == NULL);
    assert(sk_prefetch_create(1025) == NULL);
    sk_prefetch *pf = sk_prefetch_create(4);
    assert(pf);

    uint64_t j1 = sk_prefetch_enqueue(pf, 10, 1);
    uint64_t j2 = sk_prefetch_enqueue(pf, 11, 3);
    uint64_t j3 = sk_prefetch_enqueue(pf, 10, 5); /* deduplicate + raise priority */
    assert(j1 && j2 && j3 == j1);
    assert(!sk_prefetch_is_cancelled(pf, j1));

    uint64_t id = 0;
    uint32_t page = 0;
    assert(sk_prefetch_next(pf, &id, &page) == SK_OK && id == j1 && page == 10);
    assert(sk_prefetch_cancel(pf, j2) == SK_OK);
    assert(sk_prefetch_cancel(pf, j2) == SK_IDLE);
    assert(sk_prefetch_next(pf, &id, &page) == SK_IDLE);

    /* Generation-based cancellation */
    uint64_t old_job = sk_prefetch_enqueue(pf, 20, 2);
    assert(!sk_prefetch_is_cancelled(pf, old_job));
    sk_prefetch_cancel_all(pf);
    assert(sk_prefetch_is_cancelled(pf, old_job));

    /* Reading window plan: forward from page 5 of 10 -> 6 (p3), 7 (p2), 4 (p1) */
    sk_prefetch_plan(pf, 5, 10, 1);
    assert(sk_prefetch_next(pf, &id, &page) == SK_OK && page == 6);
    assert(sk_prefetch_next(pf, &id, &page) == SK_OK && page == 7);
    assert(sk_prefetch_next(pf, &id, &page) == SK_OK && page == 4);
    assert(sk_prefetch_next(pf, &id, &page) == SK_IDLE);

    /* Backward near boundary */
    sk_prefetch_plan(pf, 1, 10, -1);
    assert(sk_prefetch_next(pf, &id, &page) == SK_OK && page == 0);
    assert(sk_prefetch_next(pf, &id, &page) == SK_OK && page == 2);
    assert(sk_prefetch_next(pf, &id, &page) == SK_IDLE);

    sk_prefetch_destroy(pf);
    puts("prefetch tests passed");
    return 0;
}
