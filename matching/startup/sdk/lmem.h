#ifndef EOW_MATCHING_SDK_LMEM_H
#define EOW_MATCHING_SDK_LMEM_H

#include "../include/startup.h"

struct LmemHeap {
    uint32_t magic;
    unsigned char reserved04[0x2c];
    void *begin;
    void *end;
    unsigned char mutex[0x20];
    uint8_t options;
    unsigned char reserved61[7];
};

struct LmemFreeUnit {
    struct LmemFreeUnit *next;
};

struct LmemUnitHeap {
    struct LmemHeap head;
    struct LmemFreeUnit *free;
    size_t stride;
    uint32_t alignment;
    uint32_t allocated;
    unsigned char reserved80[0x10];
};

_Static_assert(offsetof(struct LmemHeap, mutex) == 0x40, "LMEM mutex");
_Static_assert(offsetof(struct LmemHeap, options) == 0x60, "LMEM flags");
_Static_assert(sizeof(struct LmemHeap) == 0x68, "LMEM common header");
_Static_assert(sizeof(struct LmemUnitHeap) == 0x90, "LMEM unit heap header");

struct LmemHeap *create_unit_heap(void *buffer, size_t size, size_t block_size, int options,
                                 int alignment, struct LmemUnitHeap *header);
struct LmemHeap *create_exp_heap(void *buffer, size_t size, int options);
void extend_unit_heap(struct LmemHeap *heap, size_t bytes);
void *allocate_unit_heap(struct LmemHeap *heap);

#endif
