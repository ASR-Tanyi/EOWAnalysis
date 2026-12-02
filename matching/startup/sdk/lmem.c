#include "lmem.h"
#include "os.h"

enum LmemOptions { LmemOptions_ThreadSafe = 4 };
enum LmemPlacement { LmemPlacement_Begin, LmemPlacement_End };

struct LmemExpBlock {
    uint16_t magic;
    uint16_t reserved02;
    uint32_t attributes;
    size_t size;
    struct LmemExpBlock *prev;
    struct LmemExpBlock *next;
};

struct LmemExpHeap {
    struct LmemHeap head;
    struct LmemExpBlock *free_first;
    struct LmemExpBlock *free_last;
    struct LmemExpBlock *used_first;
    struct LmemExpBlock *used_last;
    uint32_t state;
    uint8_t flags;
};

_Static_assert(sizeof(struct LmemExpHeap) == 0x90, "LMEM expandable heap header");
_Static_assert(sizeof(struct LmemExpBlock) == 0x20, "LMEM expandable block header");

extern void init_lmem_heap_head(struct LmemHeap *heap, uint32_t magic, void *begin, void *end, int options);
extern struct LmemHeap *create_unit_heap_impl(void *buffer, size_t size, size_t block_size, int alignment,
                                              uint16_t options, enum LmemPlacement placement,
                                              struct LmemUnitHeap *header);
extern struct LmemHeap *create_exp_heap_impl(void *buffer, size_t size, int options);
extern void extend_unit_heap_impl(struct LmemHeap *heap, size_t size);
extern void *allocate_unit_heap_impl(struct LmemHeap *heap);

void init_lmem_heap_head(struct LmemHeap *heap, uint32_t magic, void *begin, void *end, int options) {
    heap->magic = magic;
    heap->options = (uint8_t)options;
    heap->begin = begin;
    heap->end = end;
}

static uintptr_t align_up(uintptr_t value, size_t alignment) {
    return (value + alignment - 1) & ~(alignment - 1);
}

static void link_units(struct LmemFreeUnit *first, size_t stride, size_t count) {
    struct LmemFreeUnit *unit = first;
    for (size_t i = 1; i < count; ++i) {
        struct LmemFreeUnit *next = (void *)((uintptr_t)unit + stride);
        unit->next = next;
        unit = next;
    }
    unit->next = NULL;
}

struct LmemHeap *create_unit_heap_impl(void *buffer, size_t size, size_t block_size, int alignment,
                                       uint16_t options, enum LmemPlacement placement,
                                       struct LmemUnitHeap *header) {
    size_t unit_alignment = alignment > 8 ? (size_t)alignment : 8;
    uintptr_t base = (uintptr_t)buffer;
    uintptr_t end = (base + size) & ~(uintptr_t)7;
    uintptr_t first = align_up(base, unit_alignment);
    if (!header) {
        if (placement == LmemPlacement_Begin) {
            header = (void *)align_up(base, 8);
            first = align_up((uintptr_t)(header + 1), unit_alignment);
        } else if (placement == LmemPlacement_End && end >= sizeof(*header)) {
            end -= sizeof(*header);
            header = (void *)end;
        } else {
            return NULL;
        }
    }
    size_t stride = align_up(block_size, unit_alignment);
    if (first > end || !stride || stride > end - first)
        return NULL;

    size_t count = (end - first) / stride;
    init_lmem_heap_head(&header->head, 0x554e5448, (void *)first, (void *)(first + count * stride), options);
    header->free = (void *)first;
    header->stride = stride;
    link_units(header->free, stride, count);
    header->alignment = (uint32_t)unit_alignment;
    header->allocated = 0;
    return &header->head;
}

struct LmemHeap *create_unit_heap(void *buffer, size_t size, size_t block_size, int options,
                                 int alignment, struct LmemUnitHeap *header) {
    struct LmemHeap *heap = create_unit_heap_impl(buffer, size, block_size, alignment,
                                                 (uint16_t)options, LmemPlacement_Begin, header);
    if (options & LmemOptions_ThreadSafe)
        initialize_mutex(heap->mutex, false, 0);
    return heap;
}

struct LmemHeap *create_exp_heap_impl(void *buffer, size_t size, int options) {
    uintptr_t first = align_up((uintptr_t)buffer, 8);
    uintptr_t end = (uintptr_t)buffer + size;
    if (first > (end & ~(uintptr_t)3) || end - first < 0x24)
        return NULL;

    struct LmemExpHeap *heap = (void *)first;
    init_lmem_heap_head(&heap->head, 0x45585048, heap + 1, (void *)(end & ~(uintptr_t)3), (uint16_t)options);
    struct LmemExpBlock *block = heap->head.begin;
    heap->flags = 0;
    heap->state = 0;
    block->magic = 0x4652;
    block->attributes = 0;
    block->prev = NULL;
    block->next = NULL;
    block->size = (uintptr_t)heap->head.end - (uintptr_t)block - sizeof(*block);
    heap->free_first = block;
    heap->free_last = block;
    heap->used_first = NULL;
    heap->used_last = NULL;
    return &heap->head;
}

struct LmemHeap *create_exp_heap(void *buffer, size_t size, int options) {
    struct LmemHeap *heap = create_exp_heap_impl(buffer, size, options);
    if (options & LmemOptions_ThreadSafe)
        initialize_mutex(heap->mutex, false, 0);
    return heap;
}

void extend_unit_heap_impl(struct LmemHeap *heap, size_t bytes) {
    struct LmemUnitHeap *unit_heap = (struct LmemUnitHeap *)heap;
    struct LmemFreeUnit **last = &unit_heap->free;
    while (*last)
        last = &(*last)->next;
    *last = heap->end;
    link_units(*last, unit_heap->stride, bytes / unit_heap->stride);
    heap->end = (void *)((uintptr_t)heap->end + bytes);
}

void extend_unit_heap(struct LmemHeap *heap, size_t bytes) {
    if (heap->options & LmemOptions_ThreadSafe)
        lock_mutex(heap->mutex);
    extend_unit_heap_impl(heap, bytes);
    if (heap->options & LmemOptions_ThreadSafe)
        unlock_mutex(heap->mutex);
}

void *allocate_unit_heap_impl(struct LmemHeap *heap) {
    struct LmemUnitHeap *unit_heap = (struct LmemUnitHeap *)heap;
    struct LmemFreeUnit *unit = unit_heap->free;
    if (unit) {
        unit_heap->free = unit->next;
        ++unit_heap->allocated;
    }
    return unit;
}

void *allocate_unit_heap(struct LmemHeap *heap) {
    if (heap->options & LmemOptions_ThreadSafe)
        lock_mutex(heap->mutex);
    void *unit = allocate_unit_heap_impl(heap);
    if (heap->options & LmemOptions_ThreadSafe)
        unlock_mutex(heap->mutex);
    return unit;
}
