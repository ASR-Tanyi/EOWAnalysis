#pragma once

#include "../abi.h"

struct RegistryNode {
    struct RegistryNode *next;
    uint64_t hash;
    uintptr_t key;
};

struct RuntimeRegistry;

extern struct RegistryNode *f_7002749f50(struct RegistryNode *const *buckets,
                                         size_t count, uintptr_t key);
extern void f_700274ad00(struct RuntimeRegistry *registry);

static size_t bucket_for(uint64_t hash, size_t count, int power_of_two) {
    if (power_of_two)
        return hash & (count - 1);
    return hash < count ? hash : hash % count;
}
