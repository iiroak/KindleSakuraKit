// SPDX-License-Identifier: GPL-3.0-only
#include "sk_mem.h"

#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <stdint.h>

typedef struct {
    size_t freed_count;
    size_t freed_bytes;
    uintptr_t last_val;
} evict_log;

static void on_evict(void *user, void *value, size_t bytes)
{
    evict_log *log = user;
    ++log->freed_count;
    log->freed_bytes += bytes;
    log->last_val = (uintptr_t)value;
}

static void test_budget(void)
{
    sk_budget *b = sk_budget_create(1000);
    assert(b);
    sk_budget_stats st;
    assert(sk_budget_reserve(NULL, SK_MOD_SURFACE, 10) == SK_INVALID);
    assert(sk_budget_reserve(b, -1, 10) == SK_INVALID);
    assert(sk_budget_reserve(b, SK_MOD_COUNT, 10) == SK_INVALID);
    assert(sk_budget_reserve(b, SK_MOD_SURFACE, 600) == SK_OK);
    assert(sk_budget_reserve(b, SK_MOD_IMAGE, 400) == SK_OK);
    assert(sk_budget_reserve(b, SK_MOD_TEXT, 1) == SK_NOMEM);
    assert(sk_budget_reserve(b, SK_MOD_OTHER, SIZE_MAX) == SK_NOMEM);
    assert(sk_budget_release(b, SK_MOD_IMAGE, 401) == SK_INVALID);
    assert(sk_budget_release(b, SK_MOD_IMAGE, 200) == SK_OK);
    assert(sk_budget_stats_total(b, &st) == SK_OK);
    assert(st.limit == 1000 && st.used == 800 && st.peak == 1000);
    assert(st.allocs == 2 && st.releases == 1 && st.denials == 2);
    assert(sk_budget_stats_module(b, SK_MOD_IMAGE, &st) == SK_OK);
    assert(st.used == 200 && st.peak == 400 && st.allocs == 1 && st.releases == 1);
    assert(sk_budget_stats_module(b, SK_MOD_TEXT, &st) == SK_OK);
    assert(st.denials == 1 && st.used == 0);
    sk_budget_destroy(b);
}

static void test_cache(void)
{
    assert(sk_cache_create(100, 0, NULL, NULL) == NULL);
    assert(sk_cache_create(100, 65537, NULL, NULL) == NULL);
    evict_log log = {0};
    sk_cache *c = sk_cache_create(100, 3, on_evict, &log);
    assert(c);

    assert(sk_cache_put(c, 1, (void *)(uintptr_t)11, 101) == SK_INVALID);
    assert(sk_cache_put(c, 1, (void *)(uintptr_t)11, 40) == SK_OK);
    assert(sk_cache_put(c, 2, (void *)(uintptr_t)22, 40) == SK_OK);
    /* Touch key 1 so key 2 becomes LRU */
    size_t sz = 0;
    assert((uintptr_t)sk_cache_get(c, 1, &sz) == 11 && sz == 40);
    assert(sk_cache_get(c, 99, NULL) == NULL);
    /* Adding 40 bytes evicts LRU key 2 */
    assert(sk_cache_put(c, 3, (void *)(uintptr_t)33, 40) == SK_OK);
    assert(log.freed_count == 1 && log.last_val == 22 && log.freed_bytes == 40);
    assert(sk_cache_get(c, 2, NULL) == NULL);
    /* Replacing key 1 invokes on_evict on old value */
    assert(sk_cache_put(c, 1, (void *)(uintptr_t)111, 20) == SK_OK);
    assert(log.freed_count == 2 && log.last_val == 11);
    /* Entry limit eviction */
    assert(sk_cache_put(c, 4, (void *)(uintptr_t)44, 10) == SK_OK);
    assert(sk_cache_put(c, 5, (void *)(uintptr_t)55, 10) == SK_OK);
    assert(log.freed_count == 3 && log.last_val == 33);

    assert(sk_cache_remove(c, 99) == SK_IDLE);
    assert(sk_cache_remove(c, 4) == SK_OK);
    sk_cache_stats st;
    assert(sk_cache_stats_get(c, &st) == SK_OK);
    assert(st.entries == 2 && st.used_bytes == 30 && st.hits == 1 && st.misses == 2 &&
           st.evictions == 2);
    sk_cache_destroy(c);
    assert(log.freed_count == 6 && log.freed_bytes == 160);
}

int main(void)
{
    test_budget();
    test_cache();
    puts("mem tests passed");
    return 0;
}
