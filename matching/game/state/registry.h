#pragma once

#include "../abi.h"

struct RegistryNode {
    struct RegistryNode *next;
    uint64_t hash;
    uintptr_t key;
};

static size_t bucket_for(uint64_t hash, size_t count, int power_of_two) {
    if (power_of_two)
        return hash & (count - 1);
    return hash < count ? hash : hash % count;
}
