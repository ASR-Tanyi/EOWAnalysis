#include "os.h"
#include "tls_heap.h"

#include <errno.h>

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

struct TlsHeapClassInfo {
    uint16_t grouping;
    uint16_t size;
};

STARTUP_LOCAL extern const struct TlsHeapClassInfo *sdk_tls_heap_class_info;
STARTUP_LOCAL extern const uint8_t *sdk_tls_heap_size_to_class;

_Static_assert(offsetof(struct CentralHeap, mapping.begin) == 0x10, "central heap mapping bounds");
_Static_assert(offsetof(struct StandardAllocator, tls_slot) == 0x10, "SDK allocator TLS slot");
_Static_assert(offsetof(struct StandardAllocator, central_heap) == 0x18, "SDK central heap");
_Static_assert(offsetof(struct StandardAllocator, central_heap.clear) == 0x24, "SDK allocator extra state");

extern uint32_t heap_manager_set_size(void *manager, size_t size);
extern uint32_t heap_manager_allocate(void *manager, uintptr_t *out, size_t size);
extern int central_heap_init(struct CentralHeap *heap, void *memory, size_t size, uint32_t options);
extern bool central_heap_make_cache(struct CentralHeap *heap, struct CachedHeap *cache);
extern void *central_heap_allocate(struct CentralHeap *heap, size_t size, size_t align);
extern int central_heap_free(struct CentralHeap *heap, void *memory);
extern void cached_heap_query(struct CachedHeap *cache, uint32_t action);
extern void finalize_tls_heap_cache(struct TlsHeapCache *cache);
extern void *tls_heap_cache_malloc0(const struct TlsHeapCache *cache);
extern void construct_tls_central_heap(struct TlsHeapCentral *heap);
extern void destroy_tls_central_heap(struct TlsHeapCentral *heap);
extern void construct_tls_heap_cache(struct TlsHeapCache *cache, struct TlsHeapCentral *heap, uint32_t options);
extern void *cache_small_memory(struct TlsHeapCentral *heap, uint8_t size_class, size_t alignment, bool internal);
extern int uncache_small_memory(struct TlsHeapCentral *heap, void *memory);
extern struct TlsHeapSpan *allocate_tls_heap_pages(struct TlsHeapCentral *heap, size_t pages);
extern struct TlsHeapSpan *allocate_aligned_tls_heap_pages(struct TlsHeapCentral *heap, size_t pages, size_t alignment);
extern void free_tls_heap_pages(struct TlsHeapCentral *heap, struct TlsHeapSpan *span);
extern void report_invalid_heap_pointer(const void *memory);
extern void nlib_debug_break(const void *memory);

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
    heap->contended = 0;
    heap->page_count = 0;
}

void destroy_tls_central_heap(struct TlsHeapCentral *heap) {
    if (heap->page_count)
        destroy_pthread_mutex(&heap->mutex);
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

static inline __attribute__((always_inline)) void lock_central_heap(struct TlsHeapCentral *heap) {
    if (try_lock_pthread_mutex(&heap->mutex))
        lock_tls_central_heap_slow(heap);
}

static inline __attribute__((always_inline)) void unlock_central_heap(struct TlsHeapCentral *heap) {
    __atomic_store_n(&heap->contended, 0, __ATOMIC_RELAXED);
    unlock_pthread_mutex(&heap->mutex);
}

bool central_heap_make_cache(struct CentralHeap *heap, struct CachedHeap *destination) {
    if (!destination)
        return false;
    struct TlsHeapCentral *central = heap->implementation;
    uint8_t size_class = sdk_tls_heap_size_to_class[0x35];
    lock_central_heap(central);
    struct TlsHeapCache *cache = cache_small_memory(central, size_class, 0, true);
    unlock_central_heap(central);
    if (!cache)
        return false;

    construct_tls_heap_cache(cache, heap->implementation, heap->mapping.options);
    central = heap->implementation;
    lock_central_heap(central);
    uint32_t divisor = ++central->cache_count * 2;
    central->cache_limit = divisor ? (uint32_t)(central->page_count * TlsHeapPageSize / divisor) : 0;
    unlock_central_heap(central);
    cached_heap_reset(destination, cache);
    return true;
}

void *central_heap_allocate(struct CentralHeap *heap, size_t size, size_t alignment) {
    if (size > INT64_MAX || (alignment & (alignment - 1)))
        return NULL;
    struct TlsHeapCentral *central = heap->implementation;
    if (size == 0) {
        if (central->malloc0 == 0 || central->malloc0 >= alignment)
            return (void *)central->malloc0;
        size = 1;
    }

    if (alignment > TlsHeapPageSize) {
        size_t pages = (size + TlsHeapPageSize - 1) / TlsHeapPageSize;
        lock_central_heap(central);
        struct TlsHeapSpan *span = allocate_aligned_tls_heap_pages(central, pages, alignment);
        void *memory = span ? (void *)span->begin : NULL;
        unlock_central_heap(central);
        return memory;
    }

    size_t rounded = (size + alignment - 1) & -alignment;
    if (rounded <= 0xbf0) {
        uint8_t size_class = sdk_tls_heap_size_to_class[(rounded + 15) / 16];
        if (!rounded) {
            if (size_class)
                return NULL;
        } else {
            size_t slot_size = TlsHeapPageSize;
            if (size_class) {
                for (; size_class < 57; ++size_class) {
                    size_t candidate = sdk_tls_heap_class_info[size_class].size;
                    if (!(candidate & (alignment - 1))) {
                        slot_size = candidate;
                        break;
                    }
                }
            }
            rounded = slot_size;
            if (rounded <= 0xbf0) {
                size_class = sdk_tls_heap_size_to_class[(rounded + 15) / 16];
                if (size_class) {
                    if (!rounded)
                        return NULL;
                    lock_central_heap(central);
                    void *memory = cache_small_memory(central, size_class, alignment, false);
                    unlock_central_heap(central);
                    return memory;
                }
            }
        }
    }

    size_t pages = (rounded + TlsHeapPageSize - 1) / TlsHeapPageSize;
    lock_central_heap(central);
    struct TlsHeapSpan *span = allocate_tls_heap_pages(central, pages);
    void *memory = span ? (void *)span->begin : NULL;
    unlock_central_heap(central);
    return memory;
}

void report_invalid_heap_pointer(const void *memory) {
    nlib_debug_break(memory);
}

void nlib_debug_break(const void *memory) {
    (void)memory;
    __asm__ volatile("udf #0x8002");
}

int central_heap_free(struct CentralHeap *heap, void *memory) {
    uintptr_t address = (uintptr_t)memory;
    if (!address || address == TlsHeapPageSize)
        return 0;
    if (address & 7)
        return EFAULT;
    struct TlsHeapCentral *central = heap->implementation;
    size_t page = (address - (uintptr_t)central) / TlsHeapPageSize;
    if (page >= central->page_count) {
        report_invalid_heap_pointer(memory);
        return EFAULT;
    }
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    if (central->page_tags[page]) {
        lock_central_heap(central);
        int result = uncache_small_memory(central, memory);
        unlock_central_heap(central);
        if (result)
            report_invalid_heap_pointer(memory);
        return result;
    }
    if (address & (TlsHeapPageSize - 1)) {
        report_invalid_heap_pointer(memory);
        return EFAULT;
    }
    lock_central_heap(central);
    struct TlsHeapSpan *span = page < central->page_count ? central->page_spans[page] : NULL;
    if (span)
        free_tls_heap_pages(central, span);
    unlock_central_heap(central);
    return span ? 0 : EFAULT;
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
