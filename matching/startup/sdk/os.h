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

void construct_critical_section(uint32_t *lock);
void enter_critical_section(void *lock);
void leave_critical_section(void *lock);
void construct_condition_variable(uint32_t *condition);
unsigned char *get_current_thread(void);
void initialize_reader_writer_lock(void *lock);
void sdk_mutex_lock(void *lock);
void sdk_mutex_unlock(void *lock);
void acquire_write_lock(void *lock);
void release_write_lock(void *lock);

void query_process_regions(struct ProcessRegions *regions, uint32_t handle);
void construct_stack_address_allocator(void *storage);
void construct_address_space_allocator(void *storage, uintptr_t begin, uintptr_t end, size_t guard_size,
                                       const struct AddressRegion *excluded, size_t count);
void construct_vamm_manager(void *storage);
bool is_virtual_address_memory_enabled(void);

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
