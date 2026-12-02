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

_Static_assert(sizeof(struct VammRange) == 0x30, "VAMM range node");
_Static_assert(offsetof(struct VammAllocator, pool) == 0x18, "VAMM range pool");
_Static_assert(offsetof(struct VammRangePool, heap) == 0xb0, "VAMM unit heap");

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
