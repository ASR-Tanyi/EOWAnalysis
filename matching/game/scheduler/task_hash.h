#pragma once

#include "scheduler.h"

extern _Noreturn void f_70003358d0(void);
extern size_t next_prime(size_t) __asm__("_ZNSt3__112__next_primeEm");
extern void f_7000356640(struct TaskTable *, size_t);
extern void f_7000355520(struct TaskTable *, int32_t key, int32_t id);
extern void f_7000c3c050(struct TaskTable *, int32_t id);

static inline uint64_t task_id_hash(int32_t id) {
    return (uint64_t)(int64_t)id;
}

static inline size_t task_bucket(uint64_t hash, size_t count, _Bool power_of_two) {
    if (power_of_two)
        return hash & (count - 1);
    return hash < count ? hash : hash % count;
}

static inline struct TaskHashNode *find_task_id(const struct TaskTable *table, int32_t id) {
    size_t count = table->bucket_count;
    if (!count)
        return NULL;
    uint64_t hash = task_id_hash(id);
    _Bool power_of_two = __builtin_popcountll(count) < 2;
    size_t bucket = task_bucket(hash, count, power_of_two);
    struct TaskHashNode **head = table->buckets[bucket];
    if (!head)
        return NULL;
    for (struct TaskHashNode *node = *head; node; node = node->next) {
        if (node->hash == hash) {
            if (node->id == id)
                return node;
        } else if (task_bucket(node->hash, count, power_of_two) != bucket) {
            break;
        }
    }
    return NULL;
}

static inline void link_task_hash_node(struct TaskTable *table, struct TaskHashNode *node) {
    size_t count = table->bucket_count;
    _Bool power_of_two = (count & (count - 1)) == 0;
    size_t bucket = task_bucket(node->hash, count, power_of_two);
    struct TaskHashNode **previous = table->buckets[bucket];
    if (!previous) {
        previous = &table->first;
        table->buckets[bucket] = previous;
        if (*previous) {
            size_t next_bucket = task_bucket((*previous)->hash, count, power_of_two);
            table->buckets[next_bucket] = &node->next;
        }
    }
    node->next = *previous;
    *previous = node;
    ++table->size;
}

static inline void unlink_task_hash_node(struct TaskTable *table, struct TaskHashNode *node) {
    size_t count = table->bucket_count;
    _Bool power_of_two = __builtin_popcountll(count) < 2;
    size_t bucket = task_bucket(node->hash, count, power_of_two);
    struct TaskHashNode **previous = table->buckets[bucket];
    while (*previous != node)
        previous = &(*previous)->next;

    /* A bucket points to the link preceding its first node. */
    if (previous == &table->first ||
        task_bucket(((const struct TaskHashNode *)previous)->hash, count, power_of_two) != bucket) {
        if (!node->next || task_bucket(node->next->hash, count, power_of_two) != bucket)
            table->buckets[bucket] = NULL;
    }
    if (node->next) {
        size_t next_bucket = task_bucket(node->next->hash, count, power_of_two);
        if (next_bucket != bucket)
            table->buckets[next_bucket] = previous;
    }
    *previous = node->next;
    node->next = NULL;
    --table->size;
}

static inline size_t buckets_for_insert(const struct TaskTable *table) {
    size_t old = table->bucket_count;
    float next_size = (float)(table->size + 1);
    float load = table->max_load_factor;
    if (old && !((float)old * load < next_size))
        return old;

    size_t grown = (old * 2) | (old < 3 || (old & (old - 1)) != 0);
    size_t needed = (size_t)__builtin_ceilf(next_size / load);
    size_t count = grown > needed ? grown : needed;
    if (count == 1)
        count = 2;
    else if ((count & (count - 1)) != 0)
        count = next_prime(count);
    if (count < old) {
        size_t minimum = (size_t)__builtin_ceilf((float)table->size / load);
        if (old >= 3 && __builtin_popcountll(old) < 2) {
            if (minimum > 1)
                minimum = UINT64_C(1) << (64 - __builtin_clzll(minimum - 1));
        } else {
            minimum = next_prime(minimum);
        }
        if (minimum > count)
            count = minimum;
        if (count > old)
            count = old;
    }
    return count;
}

static inline __attribute__((always_inline)) void rehash_task_table(struct TaskTable *table, size_t count) {
    if (count > SIZE_MAX / sizeof(*table->buckets))
        f_70003358d0();
    struct TaskHashNode ***buckets = count ? _Znwm(count * sizeof(*buckets)) : NULL;
    struct TaskHashNode ***old = table->buckets;
    table->buckets = buckets;
    if (old)
        _ZdlPv(old);
    table->bucket_count = count;
    if (!count)
        return;

    for (size_t i = 0; i < count; ++i)
        table->buckets[i] = NULL;

    struct TaskHashNode *previous = table->first;
    if (!previous)
        return;
    _Bool power_of_two = (count & (count - 1)) == 0;
    size_t previous_bucket = task_bucket(previous->hash, count, power_of_two);
    table->buckets[previous_bucket] = &table->first;
    while (previous->next) {
        struct TaskHashNode *node = previous->next;
        size_t bucket = task_bucket(node->hash, count, power_of_two);
        if (bucket == previous_bucket) {
            previous = node;
        } else if (!table->buckets[bucket]) {
            table->buckets[bucket] = &previous->next;
            previous = node;
            previous_bucket = bucket;
        } else {
            previous->next = node->next;
            node->next = *table->buckets[bucket];
            *table->buckets[bucket] = node;
        }
    }
}
