#include "lmem.h"
#include "os.h"

struct VammRange {
    struct VammRange *child[2];
    struct VammRange *parent;
    uint32_t red;
    uintptr_t base;
    size_t size;
};

struct VammRangePool {
    uintptr_t base;
    uintptr_t mapped_end;
    uintptr_t limit;
    size_t page_size;
    struct LmemUnitHeap header;
    struct LmemHeap *heap;
};

struct VammAllocator {
    uintptr_t base;
    size_t size;
    struct VammRange *root;
    struct VammRangePool pool;
};

enum VammResult {
    VammResult_Busy = 0x803,
    VammResult_InvalidRange = 0xe03,
    VammResult_OutOfMemory = 0x1003,
    VammResult_OutOfResource = 0x1203,
    VammResult_NoAddress = 0x1803,
};

_Static_assert(sizeof(struct VammRange) == 0x30, "VAMM range node");
_Static_assert(offsetof(struct VammAllocator, pool) == 0x18, "VAMM range pool");
_Static_assert(offsetof(struct VammRangePool, heap) == 0xb0, "VAMM unit heap");

extern uint32_t allocate_vamm_address(struct VammManager *manager, uintptr_t *address, size_t size);
extern uint32_t map_vamm_pages(struct VammManager *manager, uintptr_t address, size_t size);
extern uint32_t free_vamm_address(struct VammManager *manager, uintptr_t address);
extern void remove_vamm_range(struct VammAllocator *allocator, struct VammRange *range);

static void rotate_range(struct VammRange **root, struct VammRange *pivot, unsigned side) {
    struct VammRange *child = pivot->child[side];
    struct VammRange *parent = pivot->parent;
    pivot->child[side] = child->child[side ^ 1];
    if (pivot->child[side])
        pivot->child[side]->parent = pivot;
    child->parent = parent;
    if (parent)
        parent->child[pivot == parent->child[1]] = child;
    else
        *root = child;
    child->child[side ^ 1] = pivot;
    pivot->parent = child;
}

void insert_vamm_range(struct VammRange **root, struct VammRange *range) {
    struct VammRange **link = root;
    struct VammRange *parent = NULL;
    while (*link) {
        parent = *link;
        if (parent->base == range->base)
            return;
        link = &parent->child[range->base > parent->base];
    }
    range->child[0] = NULL;
    range->child[1] = NULL;
    range->parent = parent;
    range->red = 1;
    *link = range;

    while ((parent = range->parent) && parent->red) {
        struct VammRange *grandparent = parent->parent;
        unsigned side = parent == grandparent->child[1];
        struct VammRange *uncle = grandparent->child[side ^ 1];
        if (uncle && uncle->red) {
            uncle->red = 0;
            parent->red = 0;
            grandparent->red = 1;
            range = grandparent;
            continue;
        }
        if (range == parent->child[side ^ 1]) {
            rotate_range(root, parent, side ^ 1);
            range = parent;
            parent = range->parent;
        }
        parent->red = 0;
        grandparent->red = 1;
        rotate_range(root, grandparent, side);
    }
    (*root)->red = 0;
}

struct VammRange *allocate_vamm_range(struct VammRangePool *pool) {
    struct VammRange *range = allocate_unit_heap(pool->heap);
    if (range)
        return range;
    if (pool->mapped_end >= pool->limit)
        abort_without_message();

    uint32_t result = svc_map_physical_memory(pool->mapped_end, pool->page_size);
    if (result == 0) {
        size_t page_size = pool->page_size;
        pool->mapped_end += page_size;
        extend_unit_heap(pool->heap, page_size);
    } else if (!is_horizon_memory_exhaustion(result)) {
        abort_with_result(&result);
    }
    return allocate_unit_heap(pool->heap);
}

void initialize_vamm_allocator(void *storage, uintptr_t base, size_t size) {
    struct VammAllocator *allocator = storage;
    const size_t metadata_span = 0x3fe00000;
    struct VammRangePool *pool = &allocator->pool;
    allocator->base = base;
    allocator->size = size;
    allocator->root = NULL;
    pool->base = base;
    pool->limit = base + metadata_span;
    pool->page_size = 0x1000;

    uint32_t result = svc_map_physical_memory(base, pool->page_size);
    if (result && !is_horizon_memory_exhaustion(result))
        abort_with_result(&result);
    pool->mapped_end = pool->base + pool->page_size;
    pool->heap = create_unit_heap((void *)pool->base, pool->page_size, sizeof(struct VammRange),
                                  0, 8, &pool->header);

    struct VammRange *reserved = allocate_vamm_range(pool);
    reserved->base = allocator->base;
    reserved->size = metadata_span;
    insert_vamm_range(&allocator->root, reserved);

    struct VammRange *end = allocate_vamm_range(pool);
    end->base = allocator->base + allocator->size;
    end->size = 0;
    insert_vamm_range(&allocator->root, end);
}

uint32_t allocate_address_region(uintptr_t *address, size_t size) {
    return allocate_vamm_address((void *)(sdk_os_manager_slot + 0x420), address, size);
}

uint32_t allocate_memory_pages(uintptr_t address, size_t size) {
    return map_vamm_pages((void *)(sdk_os_manager_slot + 0x420), address, size);
}

uint32_t free_address_region(uintptr_t address) {
    return free_vamm_address((void *)(sdk_os_manager_slot + 0x420), address);
}

static struct VammRange *last_range(struct VammRange *range) {
    if (range)
        while (range->child[1])
            range = range->child[1];
    return range;
}

static struct VammRange *previous_range(struct VammRange *range) {
    if (range->child[0])
        return last_range(range->child[0]);
    struct VammRange *parent = range->parent;
    while (parent && range == parent->child[0]) {
        range = parent;
        parent = parent->parent;
    }
    return parent;
}

uint32_t allocate_vamm_address(struct VammManager *manager, uintptr_t *address, size_t size) {
    const size_t guard = 0x1000;
    const size_t alignment = size < 0x200000 ? 0x10000 : 0x200000;
    acquire_write_lock(manager->lock);
    struct VammAllocator *allocator = manager->allocator;
    struct VammRange *entry = allocate_vamm_range(&allocator->pool);
    if (!entry) {
        release_write_lock(manager->lock);
        return VammResult_OutOfMemory;
    }
    struct VammRange *upper = last_range(allocator->root);
    for (struct VammRange *lower = previous_range(upper); lower; lower = previous_range(lower)) {
        uintptr_t gap_begin = lower->base + lower->size;
        uintptr_t gap_end = upper->base;
        upper = lower;
        if (gap_end - gap_begin - 2 * guard < size)
            continue;
        uintptr_t begin = (gap_begin + alignment + guard - 1) & ~(alignment - 1);
        if (begin + size > gap_end - guard)
            continue;
        entry->base = begin;
        entry->size = size;
        insert_vamm_range(&allocator->root, entry);
        begin = entry->base;
        release_write_lock(manager->lock);
        *address = begin;
        return 0;
    }
    release_write_lock(manager->lock);
    return VammResult_NoAddress;
}

static struct VammRange *first_range_at_or_after(struct VammRange *range, uintptr_t address) {
    struct VammRange *next = NULL;
    while (range) {
        if (range->base == address)
            return range;
        if (range->base > address) {
            next = range;
            range = range->child[0];
        } else {
            range = range->child[1];
        }
    }
    return next;
}

static inline __attribute__((always_inline)) uint32_t mapping_result(uint32_t result) {
    if (!result)
        return 0;
    switch (result & 0x3fffff) {
    case 0xce01: return VammResult_OutOfResource;
    case 0xd001: case 0x10801: return VammResult_OutOfMemory;
    default: abort_with_result(&result);
    }
}

uint32_t map_vamm_pages(struct VammManager *manager, uintptr_t address, size_t size) {
    acquire_read_lock(manager->lock);
    struct VammRange *upper = first_range_at_or_after(manager->allocator->root, address);
    bool reserved = false;
    if (upper && upper->base == address) {
        reserved = size <= upper->size;
    } else if (upper) {
        struct VammRange *lower = previous_range(upper);
        uintptr_t end = address + size;
        reserved = lower && end >= address && address >= lower->base && end <= lower->base + lower->size;
    }
    uint32_t result = reserved ? mapping_result(svc_map_physical_memory(address, size)) : VammResult_InvalidRange;
    release_read_lock(manager->lock);
    return result;
}

uint32_t free_vamm_address(struct VammManager *manager, uintptr_t address) {
    acquire_write_lock(manager->lock);
    struct VammRange *entry = first_range_at_or_after(manager->allocator->root, address);
    uint32_t result = VammResult_InvalidRange;
    if (entry && entry->base == address) {
        uint32_t raw = svc_unmap_physical_memory(address, entry->size);
        if (raw == 0) {
            remove_vamm_range(manager->allocator, entry);
            result = 0;
        } else if ((raw & 0x3fffff) == 0xd401) {
            result = VammResult_Busy;
        } else {
            result = mapping_result(raw);
        }
    }
    release_write_lock(manager->lock);
    return result;
}
