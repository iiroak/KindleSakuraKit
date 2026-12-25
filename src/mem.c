// SPDX-License-Identifier: GPL-3.0-only
#include "sk_mem.h"

#include <stdlib.h>

enum { SK_CACHE_MAX_ENTRIES = 65536 };
#define SK_NONE UINT32_MAX

struct sk_budget {
    sk_budget_stats total;
    sk_budget_stats modules[SK_MOD_COUNT];
};

sk_budget *sk_budget_create(size_t limit_bytes)
{
    sk_budget *b = calloc(1, sizeof(*b));
    if (!b) return NULL;
    b->total.limit = limit_bytes;
    for (int i = 0; i < SK_MOD_COUNT; ++i)
        b->modules[i].limit = limit_bytes;
    return b;
}

void sk_budget_destroy(sk_budget *b)
{
    free(b);
}

int sk_budget_reserve(sk_budget *b, int module_id, size_t bytes)
{
    if (!b || module_id < 0 || module_id >= SK_MOD_COUNT) return SK_INVALID;
    if (bytes > b->total.limit || b->total.used > b->total.limit - bytes) {
        ++b->total.denials;
        ++b->modules[module_id].denials;
        return SK_NOMEM;
    }
    b->total.used += bytes;
    if (b->total.used > b->total.peak) b->total.peak = b->total.used;
    ++b->total.allocs;

    sk_budget_stats *m = &b->modules[module_id];
    m->used += bytes;
    if (m->used > m->peak) m->peak = m->used;
    ++m->allocs;
    return SK_OK;
}

int sk_budget_release(sk_budget *b, int module_id, size_t bytes)
{
    if (!b || module_id < 0 || module_id >= SK_MOD_COUNT) return SK_INVALID;
    sk_budget_stats *m = &b->modules[module_id];
    if (bytes > m->used || bytes > b->total.used) return SK_INVALID;
    m->used -= bytes;
    ++m->releases;
    b->total.used -= bytes;
    ++b->total.releases;
    return SK_OK;
}

int sk_budget_stats_total(const sk_budget *b, sk_budget_stats *out)
{
    if (!b || !out) return SK_INVALID;
    *out = b->total;
    return SK_OK;
}

int sk_budget_stats_module(const sk_budget *b, int module_id, sk_budget_stats *out)
{
    if (!b || !out || module_id < 0 || module_id >= SK_MOD_COUNT) return SK_INVALID;
    *out = b->modules[module_id];
    return SK_OK;
}

typedef struct cache_node {
    uint64_t key;
    void *value;
    size_t bytes;
    uint32_t prev;
    uint32_t next;
    uint8_t used;
} cache_node;

struct sk_cache {
    size_t max_bytes;
    size_t used_bytes;
    size_t max_entries;
    size_t entries;
    uint64_t hits;
    uint64_t misses;
    uint64_t evictions;
    uint32_t head; /* MRU */
    uint32_t tail; /* LRU */
    sk_cache_free_fn on_evict;
    void *user;
    cache_node nodes[];
};

sk_cache *sk_cache_create(size_t max_bytes, size_t max_entries,
                          sk_cache_free_fn on_evict, void *user)
{
    if (!max_entries || max_entries > SK_CACHE_MAX_ENTRIES) return NULL;
    if (max_entries > (SIZE_MAX - sizeof(sk_cache)) / sizeof(cache_node)) return NULL;
    sk_cache *c = calloc(1, sizeof(*c) + max_entries * sizeof(cache_node));
    if (!c) return NULL;
    c->max_bytes = max_bytes;
    c->max_entries = max_entries;
    c->head = SK_NONE;
    c->tail = SK_NONE;
    c->on_evict = on_evict;
    c->user = user;
    for (size_t i = 0; i < max_entries; ++i) {
        c->nodes[i].prev = SK_NONE;
        c->nodes[i].next = SK_NONE;
    }
    return c;
}

static void unlink_node(sk_cache *c, uint32_t idx)
{
    cache_node *n = &c->nodes[idx];
    if (n->prev != SK_NONE) c->nodes[n->prev].next = n->next;
    else c->head = n->next;
    if (n->next != SK_NONE) c->nodes[n->next].prev = n->prev;
    else c->tail = n->prev;
    n->prev = SK_NONE;
    n->next = SK_NONE;
}

static void push_front(sk_cache *c, uint32_t idx)
{
    cache_node *n = &c->nodes[idx];
    n->prev = SK_NONE;
    n->next = c->head;
    if (c->head != SK_NONE) c->nodes[c->head].prev = idx;
    else c->tail = idx;
    c->head = idx;
}

static uint32_t find_key(const sk_cache *c, uint64_t key)
{
    for (uint32_t cur = c->head; cur != SK_NONE; cur = c->nodes[cur].next) {
        if (c->nodes[cur].key == key) return cur;
    }
    return SK_NONE;
}

static uint32_t find_free(const sk_cache *c)
{
    for (uint32_t i = 0; i < (uint32_t)c->max_entries; ++i) {
        if (!c->nodes[i].used) return i;
    }
    return SK_NONE;
}

static void drop_slot(sk_cache *c, uint32_t idx, int is_eviction)
{
    cache_node *n = &c->nodes[idx];
    void *val = n->value;
    size_t bytes = n->bytes;
    unlink_node(c, idx);
    n->used = 0;
    n->key = 0;
    n->value = NULL;
    n->bytes = 0;
    c->used_bytes -= bytes;
    --c->entries;
    if (is_eviction) ++c->evictions;
    if (c->on_evict) c->on_evict(c->user, val, bytes);
}

void sk_cache_clear(sk_cache *c)
{
    if (!c) return;
    while (c->tail != SK_NONE)
        drop_slot(c, c->tail, 0);
}

void sk_cache_destroy(sk_cache *c)
{
    if (!c) return;
    sk_cache_clear(c);
    free(c);
}

int sk_cache_put(sk_cache *c, uint64_t key, void *value, size_t bytes)
{
    if (!c || bytes > c->max_bytes) return SK_INVALID;
    uint32_t existing = find_key(c, key);
    if (existing != SK_NONE)
        drop_slot(c, existing, 0);
    while (c->tail != SK_NONE &&
           (c->entries >= c->max_entries || bytes > c->max_bytes - c->used_bytes)) {
        drop_slot(c, c->tail, 1);
    }
    uint32_t slot = find_free(c);
    if (slot == SK_NONE) return SK_NOMEM;
    cache_node *n = &c->nodes[slot];
    n->key = key;
    n->value = value;
    n->bytes = bytes;
    n->used = 1;
    push_front(c, slot);
    c->used_bytes += bytes;
    ++c->entries;
    return SK_OK;
}

void *sk_cache_get(sk_cache *c, uint64_t key, size_t *bytes_out)
{
    if (!c) return NULL;
    uint32_t idx = find_key(c, key);
    if (idx == SK_NONE) {
        ++c->misses;
        return NULL;
    }
    ++c->hits;
    if (idx != c->head) {
        unlink_node(c, idx);
        push_front(c, idx);
    }
    if (bytes_out) *bytes_out = c->nodes[idx].bytes;
    return c->nodes[idx].value;
}

int sk_cache_remove(sk_cache *c, uint64_t key)
{
    if (!c) return SK_INVALID;
    uint32_t idx = find_key(c, key);
    if (idx == SK_NONE) return SK_IDLE;
    drop_slot(c, idx, 0);
    return SK_OK;
}

int sk_cache_stats_get(const sk_cache *c, sk_cache_stats *out)
{
    if (!c || !out) return SK_INVALID;
    *out = (sk_cache_stats){
        .max_bytes = c->max_bytes,
        .used_bytes = c->used_bytes,
        .entries = c->entries,
        .max_entries = c->max_entries,
        .hits = c->hits,
        .misses = c->misses,
        .evictions = c->evictions,
    };
    return SK_OK;
}
