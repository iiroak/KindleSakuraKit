// SPDX-License-Identifier: GPL-3.0-only
#ifndef SK_MEM_H
#define SK_MEM_H

#include "sakurakit.h"

#ifdef __cplusplus
extern "C" {
#endif

enum {
    SK_MOD_SURFACE = 0,
    SK_MOD_IMAGE = 1,
    SK_MOD_TEXT = 2,
    SK_MOD_CACHE = 3,
    SK_MOD_UI = 4,
    SK_MOD_OTHER = 5,
    SK_MOD_COUNT = 6
};

typedef struct sk_budget sk_budget;
typedef struct sk_budget_stats {
    size_t limit;
    size_t used;
    size_t peak;
    uint64_t allocs;
    uint64_t releases;
    uint64_t denials;
} sk_budget_stats;

sk_budget *sk_budget_create(size_t limit_bytes);
void sk_budget_destroy(sk_budget *b);
int sk_budget_reserve(sk_budget *b, int module_id, size_t bytes);
int sk_budget_release(sk_budget *b, int module_id, size_t bytes);
int sk_budget_stats_total(const sk_budget *b, sk_budget_stats *out);
int sk_budget_stats_module(const sk_budget *b, int module_id, sk_budget_stats *out);

typedef struct sk_cache sk_cache;
typedef void (*sk_cache_free_fn)(void *user, void *value, size_t bytes);
typedef struct sk_cache_stats {
    size_t max_bytes;
    size_t used_bytes;
    size_t entries;
    size_t max_entries;
    uint64_t hits;
    uint64_t misses;
    uint64_t evictions;
} sk_cache_stats;

/* Fixed-slot byte-bounded LRU cache. Zero heap allocation on put/get. */
sk_cache *sk_cache_create(size_t max_bytes, size_t max_entries,
                          sk_cache_free_fn on_evict, void *user);
void sk_cache_destroy(sk_cache *c);
int sk_cache_put(sk_cache *c, uint64_t key, void *value, size_t bytes);
void *sk_cache_get(sk_cache *c, uint64_t key, size_t *bytes_out);
int sk_cache_remove(sk_cache *c, uint64_t key);
void sk_cache_clear(sk_cache *c);
int sk_cache_stats_get(const sk_cache *c, sk_cache_stats *out);

#ifdef __cplusplus
}
#endif
#endif
