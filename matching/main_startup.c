#include "rtld.h"

struct StandardAllocator;

RTLD_LOCAL extern size_t startup_heap_size;
RTLD_LOCAL extern uintptr_t startup_heap_block;
RTLD_LOCAL extern struct StandardAllocator startup_allocator;

extern void query_memory_info(struct StartupMemoryInfo *out);
extern void set_memory_heap_size(size_t size);
extern void allocate_memory_block(uintptr_t *out, size_t size);
extern void construct_standard_allocator(struct StandardAllocator *allocator);
extern void initialize_standard_allocator(struct StandardAllocator *allocator, void *memory, size_t bytes, bool thread_safe);
extern void *standard_allocate(struct StandardAllocator *allocator, size_t size, size_t align);
extern void standard_free(struct StandardAllocator *allocator, void *memory);
extern void set_thread_local_memory_allocator(void *(*allocate)(size_t, size_t), void (*release)(void *, size_t));

RTLD_LOCAL void *allocate_thread_local_memory(size_t size, size_t align) {
    return standard_allocate(&startup_allocator, size, align);
}

RTLD_LOCAL void free_thread_local_memory(void *memory, size_t size) {
    (void)size;
    if (memory)
        standard_free(&startup_allocator, memory);
}

void nninitStartup(void) {
    struct StartupMemoryInfo memory;
    query_memory_info(&memory);
    startup_heap_size = (memory.total - memory.used) & ~(size_t)0x1fffff;
    set_memory_heap_size(startup_heap_size);
    allocate_memory_block(&startup_heap_block, startup_heap_size);
    construct_standard_allocator(&startup_allocator);
    initialize_standard_allocator(&startup_allocator, (void *)startup_heap_block, startup_heap_size, true);
    set_thread_local_memory_allocator(allocate_thread_local_memory, free_thread_local_memory);
}
