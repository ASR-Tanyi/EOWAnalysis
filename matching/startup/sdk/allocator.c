#include "os.h"

struct TlsHeapCache {
    uintptr_t reserved;
    void *(*allocate)(struct TlsHeapCache *, size_t, size_t);
    int (*release)(struct TlsHeapCache *, void *);
    unsigned char reserved18[0x28];
    const struct TlsHeapCacheState *state;
};

struct TlsHeapCacheState {
    unsigned char reserved00[0x30];
    void *malloc0;
};

struct CachedHeap {
    struct TlsHeapCache *implementation;
};

struct __attribute__((packed, aligned(4))) AllocatorExtraState {
    uint64_t words[2];
    uint32_t last;
};

struct TlsHeapCentral {
    void *memory;
    unsigned char reserved08[0x30];
    unsigned char mutex[8];
    uint8_t initialized;
};

struct CentralHeap {
    struct TlsHeapCentral *implementation;
    uint8_t virtual_backing;
    union {
        struct __attribute__((packed, aligned(4))) {
            uint32_t options;
            uintptr_t begin;
            uintptr_t end;
        } mapping;
        struct AllocatorExtraState clear;
    };
};

struct StandardAllocator {
    union {
        uint16_t zero;
        struct {
            bool initialized;
            bool use_thread_cache;
        } flags;
    } state;
    uintptr_t reserved08;
    uint32_t tls_slot;
    struct CentralHeap central_heap;
};

_Static_assert(offsetof(struct TlsHeapCentral, initialized) == 0x40, "central TLS heap state");
_Static_assert(offsetof(struct CentralHeap, mapping.begin) == 0x10, "central heap mapping bounds");
_Static_assert(offsetof(struct StandardAllocator, tls_slot) == 0x10, "SDK allocator TLS slot");
_Static_assert(offsetof(struct StandardAllocator, central_heap) == 0x18, "SDK central heap");
_Static_assert(offsetof(struct StandardAllocator, central_heap.clear) == 0x24, "SDK allocator extra state");

extern uint32_t heap_manager_set_size(void *manager, size_t size);
extern uint32_t heap_manager_allocate(void *manager, uintptr_t *out, size_t size);
extern int central_heap_init(struct CentralHeap *heap, void *memory, size_t size, uint32_t options);
extern bool central_heap_make_cache(struct CentralHeap *heap, struct CachedHeap *cache);
extern void *central_heap_allocate(struct CentralHeap *heap, size_t size, size_t align);
extern void central_heap_free(struct CentralHeap *heap, void *memory);
extern void cached_heap_query(struct CachedHeap *cache, uint32_t action);
extern void finalize_tls_heap_cache(struct TlsHeapCache *cache);
extern void *tls_heap_cache_malloc0(const struct TlsHeapCache *cache);
extern int nlib_virtual_alloc(uintptr_t *address, size_t size);
extern int nlib_virtual_free(uintptr_t address, size_t size);
extern int nlib_physical_alloc(uintptr_t address, size_t size, uint32_t permissions);
extern void construct_tls_central_heap(struct TlsHeapCentral *heap);
extern void destroy_tls_central_heap(struct TlsHeapCentral *heap);
extern int init_tls_central_heap(struct TlsHeapCentral *heap, void *memory, size_t size, bool virtual_backing,
                                 bool option8);
extern int destroy_pthread_mutex(void *mutex);

void finalize_thread_heap(uintptr_t cache);
void cached_heap_reset(struct CachedHeap *cache, struct TlsHeapCache *replacement);
void *cached_heap_allocate(struct CachedHeap *cache, size_t size, size_t align);
int cached_heap_free(struct CachedHeap *cache, void *memory);
struct TlsHeapCache *cached_heap_release(struct CachedHeap *cache);
void cached_heap_finalize(struct CachedHeap *cache);

uint32_t set_memory_heap_size(size_t size) {
    return heap_manager_set_size(sdk_os_manager_slot + 0x3f0, size);
}

uint32_t allocate_memory_block(uintptr_t *out, size_t size) {
    return heap_manager_allocate(sdk_os_manager_slot + 0x3f0, out, size);
}

void construct_standard_allocator(struct StandardAllocator *allocator) {
    allocator->state.zero = 0;
    allocator->reserved08 = 0;
    allocator->central_heap.implementation = NULL;
    allocator->central_heap.virtual_backing = 0;
    volatile struct AllocatorExtraState *extra = &allocator->central_heap.clear;
    extra->words[0] = 0;
    extra->words[1] = 0;
    extra->last = 0;
}

void construct_tls_central_heap(struct TlsHeapCentral *heap) {
    heap->initialized = 0;
    heap->memory = NULL;
}

int destroy_pthread_mutex(void *mutex) {
    *(uint8_t *)mutex = 0;
    return 0;
}

void destroy_tls_central_heap(struct TlsHeapCentral *heap) {
    if (heap->memory)
        destroy_pthread_mutex(heap->mutex);
}

int central_heap_init(struct CentralHeap *heap, void *memory, size_t size, uint32_t options) {
    const uintptr_t page_size = 0x1000;
    if (!size || (size & (page_size - 1)))
        return 22;
    if (heap->mapping.begin)
        return 17;

    bool virtual_backing = !memory;
    uintptr_t begin, end, aligned;
    if (memory) {
        uintptr_t address = (uintptr_t)memory;
        begin = (address + page_size - 1) & ~(page_size - 1);
        end = (address + size) & ~(page_size - 1);
        if (begin >= end)
            return 22;
        aligned = begin;
        size = end - begin;
    } else {
        begin = 0;
        int result = nlib_virtual_alloc(&begin, size);
        if (result)
            return result;
        if (begin & (page_size - 1)) {
            nlib_virtual_free(begin, size);
            size += page_size;
            result = nlib_virtual_alloc(&begin, size);
            if (result)
                return result;
        }
        end = begin + size;
        aligned = (begin + page_size - 1) & ~(page_size - 1);
    }
    heap->mapping.options = options;
    heap->mapping.begin = begin;
    heap->mapping.end = end;
    if (virtual_backing) {
        int result = nlib_physical_alloc(aligned, 0xa40, 3);
        if (result)
            return result;
    }

    struct TlsHeapCentral *central = (void *)aligned;
    construct_tls_central_heap(central);
    heap->implementation = central;
    int result = init_tls_central_heap(central, (void *)aligned, size, virtual_backing, (options >> 3) & 1);
    if (result)
        destroy_tls_central_heap(heap->implementation);
    else
        heap->virtual_backing = virtual_backing;
    return result;
}

void initialize_standard_allocator(struct StandardAllocator *allocator, void *memory, size_t size,
                                   bool use_thread_cache) {
    if (allocator->state.flags.initialized)
        abort_without_message();
    if (memory) {
        uintptr_t start = ((uintptr_t)memory + 0xfff) & ~(uintptr_t)0xfff;
        uintptr_t end = ((uintptr_t)memory + size) & ~(uintptr_t)0xfff;
        if (end <= start || end - start < 0x4000)
            abort_without_message();
        memory = (void *)start;
        size = end - start;
    } else if (!is_virtual_address_memory_enabled()) {
        abort_without_message();
    }
    if (central_heap_init(&allocator->central_heap, memory, size, false))
        abort_without_message();
    allocator->state.flags.use_thread_cache = use_thread_cache;
    if (use_thread_cache) {
        uint32_t result = sdk_allocate_tls_slot(&allocator->tls_slot, finalize_thread_heap);
        if (result)
            abort_with_result(&result);
    }
    allocator->state.flags.initialized = true;
}

void finalize_thread_heap(uintptr_t cache) {
    if (cache)
        finalize_tls_heap_cache((struct TlsHeapCache *)cache);
}

void *tls_heap_cache_malloc0(const struct TlsHeapCache *cache) {
    return cache->state->malloc0;
}

void *standard_allocate(struct StandardAllocator *allocator, size_t size, size_t align) {
    if (allocator->state.flags.use_thread_cache) {
        struct TlsHeapCache *implementation = (void *)get_tls_value(allocator->tls_slot);
        if (!implementation && allocator->state.flags.use_thread_cache) {
            uint32_t slot = allocator->tls_slot;
            struct CachedHeap cache = {0};
            if (central_heap_make_cache(&allocator->central_heap, &cache))
                set_tls_value(slot, (uintptr_t)cached_heap_release(&cache));
            cached_heap_finalize(&cache);
            implementation = (void *)get_tls_value(allocator->tls_slot);
        }
        if (implementation) {
            struct CachedHeap cache = {0};
            cached_heap_reset(&cache, implementation);
            void *memory = cached_heap_allocate(&cache, size, align);
            cached_heap_release(&cache);
            if (size == 0 || memory) {
                cached_heap_finalize(&cache);
                return memory;
            }
            cached_heap_reset(&cache, implementation);
            cached_heap_query(&cache, 0x10);
            set_tls_value(allocator->tls_slot, 0);
            cached_heap_finalize(&cache);
        }
    }
    return central_heap_allocate(&allocator->central_heap, size, align);
}

void standard_free(struct StandardAllocator *allocator, void *memory) {
    if (!memory)
        return;
    if (allocator->state.flags.use_thread_cache) {
        struct TlsHeapCache *implementation = (void *)get_tls_value(allocator->tls_slot);
        if (implementation) {
            struct CachedHeap cache = {0};
            cached_heap_reset(&cache, implementation);
            cached_heap_free(&cache, memory);
            cached_heap_release(&cache);
            cached_heap_finalize(&cache);
            return;
        }
    }
    central_heap_free(&allocator->central_heap, memory);
}

void cached_heap_reset(struct CachedHeap *cache, struct TlsHeapCache *replacement) {
    if (cache->implementation)
        finalize_tls_heap_cache(cache->implementation);
    cache->implementation = replacement;
}

void cached_heap_finalize(struct CachedHeap *cache) {
    if (cache->implementation) {
        finalize_tls_heap_cache(cache->implementation);
        cache->implementation = NULL;
    }
}

struct TlsHeapCache *cached_heap_release(struct CachedHeap *cache) {
    struct TlsHeapCache *result = cache->implementation;
    cache->implementation = NULL;
    return result;
}

void *cached_heap_allocate(struct CachedHeap *cache, size_t size, size_t align) {
    if ((int64_t)size < 0)
        return NULL;
    if (size == 0) {
        void *malloc0 = tls_heap_cache_malloc0(cache->implementation);
        if (!malloc0 || (uintptr_t)malloc0 >= align)
            return malloc0;
        size = 1;
    }
    return cache->implementation->allocate(cache->implementation, size, align);
}

int cached_heap_free(struct CachedHeap *cache, void *memory) {
    if (((uintptr_t)memory | 0x1000) == 0x1000)
        return 0;
    return cache->implementation->release(cache->implementation, memory);
}
