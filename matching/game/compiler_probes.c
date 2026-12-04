#include <stddef.h>
#include <stdint.h>

#include "state/registry.h"
#include "state/substate.h"

/* Fixed native-ABI probes for comparisons across Clang releases. */

struct LightingCoefficients {
    float channel[3][12];
};

extern _Noreturn void f_700275c0a8(void);

void f_700275d5bc(struct LightingCoefficients *begin,
                  const struct LightingCoefficients *end, int32_t slot,
                  const float *red, const float *green, const float *blue) {
    if ((size_t)slot >= (size_t)(end - begin))
        f_700275c0a8();
    struct LightingCoefficients *dst = &begin[slot];
    const float *channels[] = {red, green, blue};
    for (size_t channel = 0; channel < 3; ++channel) {
        for (size_t coefficient = 0; coefficient < 9; ++coefficient)
            dst->channel[channel][coefficient] = channels[channel][coefficient];
        for (size_t coefficient = 9; coefficient < 12; ++coefficient)
            dst->channel[channel][coefficient] = 0.0f;
    }
}

static uint64_t hash_pointer(uintptr_t key) {
    const uint64_t multiplier = UINT64_C(0x9ddfea08eb382d69);
    const uint64_t low = (uint64_t)(uint32_t)(key << 3) + 8;
    const uint64_t high = key >> 32;
    const uint64_t mix = (low ^ high) * multiplier;
    const uint64_t next = (high ^ mix ^ (mix >> 47)) * multiplier;
    return (next ^ (next >> 47)) * multiplier;
}

struct RegistryNode *f_7002749f50(struct RegistryNode *const *buckets,
                                  size_t count, uintptr_t key) {
    if (!count)
        return NULL;
    const uint64_t hash = hash_pointer(key);
    const int power_of_two = __builtin_popcountll(count) < 2;
    const size_t bucket = bucket_for(hash, count, power_of_two);
    struct RegistryNode *node = buckets[bucket];
    if (!node)
        return NULL;
    for (node = node->next; node; node = node->next) {
        if (node->hash == hash) {
            if (node->key == key)
                return node;
        } else if (bucket_for(node->hash, count, power_of_two) != bucket) {
            break;
        }
    }
    return NULL;
}

_Static_assert(sizeof(struct LightingCoefficients) == 0x90, "lighting record");

void f_70016b86d4(struct SubstateController *self, uint8_t previous) {
    const struct Substate *records = self->begin;
    const size_t count = self->end - records;
    const size_t active = self->active;
    self->elapsed = 0.0f;
    if (active >= count)
        f_70016b88a8();

    struct Callback *enter = records[active].enter;
    if (enter) {
        uint32_t argument = previous;
        enter->table->invoke(enter, &argument);
    }
    struct TransitionCallback *on_enter = self->on_enter;
    if (on_enter) {
        uint8_t current = self->active;
        on_enter->table->invoke(on_enter, &current, &records[active].name);
    }
}

void f_70016b8838(const struct SubstateController *self, uint8_t next) {
    const size_t active = self->active;
    if (active == 0xfe)
        return;
    if (active >= (size_t)(self->end - self->begin))
        f_70016b88a8();
    struct Callback *leave = self->begin[active].leave;
    if (leave) {
        uint32_t argument = next;
        leave->table->invoke(leave, &argument);
    }
}
