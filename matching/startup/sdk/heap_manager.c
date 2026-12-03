#include "os.h"

struct FreeLink {
    struct FreeLink *prev;
    struct FreeLink *next;
};

struct FreeBlock {
    struct FreeLink link;
    size_t size;
};

struct MemoryHeapManager {
    uintptr_t base;
    size_t size;
    size_t allocated;
    struct FreeLink free;
    uint32_t lock;
    uint32_t implementation;
};

_Static_assert(offsetof(struct MemoryHeapManager, free) == 0x18, "process heap list head");
_Static_assert(offsetof(struct MemoryHeapManager, lock) == 0x28, "process heap lock");
_Static_assert(offsetof(struct FreeBlock, size) == 0x10, "free block size");

enum HeapResult {
    HeapResult_CannotShrink = 0x803,
    HeapResult_OutOfMemory = 0x1003,
};

extern uint32_t heap_manager_set_size_impl(void *implementation, uintptr_t *base, size_t size);
extern void heap_manager_release(void *storage, uintptr_t address, size_t size);

uint32_t heap_manager_set_size_impl(void *implementation, uintptr_t *base, size_t size) {
    (void)implementation;
    uint32_t result = svc_set_heap_size(base, size);
    if (result == 0)
        return 0;
    if (is_horizon_memory_exhaustion(result))
        return HeapResult_OutOfMemory;
    abort_with_result(&result);
}

static inline void insert_before(struct FreeLink *position, struct FreeBlock *block) {
    block->link.prev = position->prev;
    block->link.next = position;
    position->prev->next = &block->link;
    position->prev = &block->link;
}

static inline void remove_block(struct FreeBlock *block) {
    block->link.prev->next = block->link.next;
    block->link.next->prev = block->link.prev;
    *block = (struct FreeBlock){0};
}

static inline struct FreeLink *merge_with_previous(struct FreeLink *head, struct FreeLink *link) {
    if (link == head || link->prev == head)
        return link;
    struct FreeBlock *block = (struct FreeBlock *)link;
    struct FreeBlock *previous = (struct FreeBlock *)link->prev;
    if ((uintptr_t)previous + previous->size != (uintptr_t)block)
        return link;
    previous->size += block->size;
    remove_block(block);
    return &previous->link;
}

static inline __attribute__((always_inline)) void add_free_block(struct MemoryHeapManager *manager,
                                                                uintptr_t address, size_t size) {
    struct FreeBlock *block = (void *)address;
    block->size = size;
    struct FreeLink *head = &manager->free;
    struct FreeLink *position = head->next;
    while (position != head && (uintptr_t)position <= (uintptr_t)block)
        position = position->next;
    insert_before(position, block);
    struct FreeLink *merged = merge_with_previous(head, &block->link);
    merge_with_previous(head, merged->next);
}

static uint32_t grow_heap(struct MemoryHeapManager *manager, size_t size) {
    uintptr_t base = 0;
    uint32_t result = heap_manager_set_size_impl(&manager->implementation, &base, size);
    if (result)
        return result;
    if (base == 0)
        return HeapResult_OutOfMemory;

    add_free_block(manager, base + manager->size, size - manager->size);
    manager->base = base;
    manager->size = size;
    return 0;
}

static uint32_t shrink_heap(struct MemoryHeapManager *manager, size_t size) {
    struct FreeLink *tail = manager->free.prev;
    if (tail == &manager->free || manager->base + size < (uintptr_t)tail)
        return HeapResult_CannotShrink;
    struct FreeBlock *block = (struct FreeBlock *)tail;
    size_t shrink = manager->size - size;
    if (block->size < shrink)
        return HeapResult_CannotShrink;
    if (block->size == shrink)
        remove_block(block);
    else
        block->size -= shrink;

    uintptr_t ignored_base = 0;
    if (heap_manager_set_size_impl(&manager->implementation, &ignored_base, size))
        abort_without_message();
    manager->size = size;
    if (size == 0)
        manager->base = 0;
    return 0;
}

uint32_t heap_manager_set_size(void *storage, size_t size) {
    struct MemoryHeapManager *manager = storage;
    void *thread_lock = get_current_thread() + 0x1a8;
    enter_critical_section(thread_lock);
    enter_critical_section(&manager->lock);
    uint32_t result = 0;
    if (size > manager->size)
        result = grow_heap(manager, size);
    else if (size < manager->size)
        result = shrink_heap(manager, size);
    leave_critical_section(&manager->lock);
    leave_critical_section(thread_lock);
    return result;
}

uint32_t heap_manager_allocate(void *storage, uintptr_t *out, size_t size) {
    struct MemoryHeapManager *manager = storage;
    void *thread_lock = get_current_thread() + 0x1a8;
    enter_critical_section(thread_lock);
    enter_critical_section(&manager->lock);

    struct FreeLink *head = &manager->free;
    struct FreeBlock *best = NULL;
    for (struct FreeLink *link = head->next; link != head; link = link->next) {
        struct FreeBlock *candidate = (struct FreeBlock *)link;
        if (candidate->size >= size && (!best || candidate->size < best->size))
            best = candidate;
    }

    uint32_t result = HeapResult_OutOfMemory;
    if (best) {
        if (best->size > size) {
            struct FreeBlock *remaining = (void *)((uintptr_t)best + size);
            remaining->size = best->size - size;
            insert_before(best->link.next, remaining);
        }
        remove_block(best);
        manager->allocated += size;
        *out = (uintptr_t)best;
        result = 0;
    }
    leave_critical_section(&manager->lock);
    leave_critical_section(thread_lock);
    return result;
}

void free_memory_block(uintptr_t address, size_t size) {
    struct MemoryHeapManager *manager = (void *)(sdk_os_manager_slot + 0x3f0);
    if (address < manager->base || address + size > manager->base + manager->size)
        abort_without_message();
    heap_manager_release(manager, address, size);
}

void heap_manager_release(void *storage, uintptr_t address, size_t size) {
    struct MemoryHeapManager *manager = storage;
    void *thread_lock = get_current_thread() + 0x1a8;
    enter_critical_section(thread_lock);
    enter_critical_section(&manager->lock);

    struct FreeLink *head = &manager->free;
    for (struct FreeLink *link = head->next; link != head; link = link->next) {
        const struct FreeBlock *block = (const struct FreeBlock *)link;
        if (address + size > (uintptr_t)block && (uintptr_t)block + block->size > address)
            abort_without_message();
    }
    set_memory_permission(address, size, 3);
    set_memory_attribute(address, size, 0);
    add_free_block(manager, address, size);
    manager->allocated -= size;

    leave_critical_section(&manager->lock);
    leave_critical_section(thread_lock);
}
