#include "../include/startup.h"

struct StandardAllocator;

STARTUP_LOCAL extern size_t startup_heap_size;
STARTUP_LOCAL extern uintptr_t startup_heap_block;
STARTUP_LOCAL extern struct StandardAllocator startup_allocator;

extern void query_memory_info(struct StartupMemoryInfo *out);
extern uint32_t set_memory_heap_size(size_t size);
extern uint32_t allocate_memory_block(uintptr_t *out, size_t size);
extern void construct_standard_allocator(struct StandardAllocator *allocator);
extern void initialize_standard_allocator(struct StandardAllocator *allocator, void *memory, size_t bytes, bool use_thread_cache);
extern void *standard_allocate(struct StandardAllocator *allocator, size_t size, size_t align);
extern void standard_free(struct StandardAllocator *allocator, void *memory);
extern void set_thread_local_memory_allocator(void *(*allocate)(size_t, size_t), void (*release)(void *, size_t));

STARTUP_LOCAL void *allocate_thread_local_memory(size_t size, size_t align) {
    return standard_allocate(&startup_allocator, size, align);
}

STARTUP_LOCAL void free_thread_local_memory(void *memory, size_t size) {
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
