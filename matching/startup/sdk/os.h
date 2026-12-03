#ifndef EOW_MATCHING_SDK_OS_H
#define EOW_MATCHING_SDK_OS_H

#include "../include/startup.h"

struct AddressRegion {
    uintptr_t base;
    size_t size;
};

struct ProcessRegions {
    struct AddressRegion excluded[2]; /* Heap, then alias. */
    struct AddressRegion aslr;
};

struct VammAllocator;

struct VammManager {
    struct AddressRegion range;
    unsigned char lock[0x30];
    struct VammAllocator *allocator;
};

STARTUP_LOCAL extern unsigned char *sdk_os_manager_slot;
STARTUP_LOCAL extern const uintptr_t *sdk_allocator_vtable_slot;

enum { ThreadHandleWaiters = 1u << 30 };

static inline unsigned char *current_thread(void) {
    return *(unsigned char **)(horizon_tls() + 0x1f8);
}

static inline uint32_t thread_handle(const unsigned char *thread) {
    return *(const uint32_t *)(thread + 0x1b0);
}

_Noreturn void abort_without_message(void);
_Noreturn void abort_with_result(const uint32_t *result);
_Noreturn void unexpected_default(void);

static inline bool is_horizon_memory_exhaustion(uint32_t result) {
    uint32_t code = result & 0x3fffff;
    return code == 0xce01 || code == 0xd001 || code == 0x10801;
}

void construct_critical_section(uint32_t *lock);
void enter_critical_section(void *lock);
void leave_critical_section(void *lock);
bool critical_section_owned_by_thread(const uint32_t *lock);
void construct_condition_variable(uint32_t *condition);
unsigned char *get_current_thread(void);
void initialize_reader_writer_lock(void *lock);
void sdk_mutex_lock(void *lock);
void sdk_mutex_unlock(void *lock);
void initialize_mutex(void *storage, bool recursive, int level);
void lock_mutex(void *storage);
void unlock_mutex(void *storage);

struct SdkRecursiveMutex {
    uint32_t lock;
    uint32_t depth;
};

void sdk_recursive_mutex_lock(struct SdkRecursiveMutex *mutex);
void sdk_recursive_mutex_unlock(struct SdkRecursiveMutex *mutex);
void acquire_write_lock(void *lock);
void release_write_lock(void *lock);
void acquire_read_lock(void *lock);
void release_read_lock(void *lock);

void query_process_regions(struct ProcessRegions *regions, uint32_t handle);
void construct_stack_address_allocator(void *storage);
void construct_address_space_allocator(void *storage, uintptr_t begin, uintptr_t end, size_t guard_size,
                                       const struct AddressRegion *excluded, size_t count);
void construct_vamm_manager(void *storage);
bool is_virtual_address_memory_enabled(void);
uint32_t allocate_address_region(uintptr_t *address, size_t size);
uint32_t free_address_region(uintptr_t address);
uint32_t allocate_memory_pages(uintptr_t address, size_t size);
uint32_t allocate_memory_block(uintptr_t *address, size_t size);
void free_memory_block(uintptr_t address, size_t size);
void set_memory_permission(uintptr_t address, size_t size, uint32_t permission);
void set_memory_attribute(uintptr_t address, size_t size, uint32_t attribute);

uint32_t allocate_application_tls_slot(uint32_t *slot, void (*destructor)(uintptr_t));
uint32_t sdk_allocate_tls_slot(uint32_t *slot, void (*destructor)(uintptr_t));
uintptr_t get_tls_value(uint32_t slot);
void set_tls_value(uint32_t slot, uintptr_t value);

static inline __attribute__((always_inline)) uint64_t query_info_or_abort(uint32_t id, uint32_t handle, uint64_t sub_id) {
    uint64_t value = 0;
    uint32_t result = svc_get_info(&value, id, handle, sub_id);
    if (result)
        abort_with_result(&result);
    return value;
}

#endif
