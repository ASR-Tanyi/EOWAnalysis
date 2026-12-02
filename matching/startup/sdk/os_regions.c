#include "os.h"

struct AddressSpaceAllocator {
    const uintptr_t *vtable;
    uint32_t lock;
    uint32_t reserved;
    uintptr_t first_page;
    uintptr_t end_page;
    size_t guard_pages;
    uintptr_t excluded_begin[2];
    uintptr_t excluded_end[2];
    size_t excluded_count;
};

struct VammManager {
    struct AddressRegion range;
    unsigned char lock[0x30];
    void *allocator;
};

_Static_assert(offsetof(struct AddressSpaceAllocator, excluded_count) == 0x48, "excluded region count");
_Static_assert(offsetof(struct VammManager, allocator) == 0x40, "VAMM allocator");

STARTUP_LOCAL extern const uintptr_t *sdk_address_space_base_vtable_slot;
STARTUP_LOCAL extern unsigned char sdk_vamm_allocator[];
extern void initialize_vamm_allocator(void *storage, uintptr_t base, size_t size);
void query_vamm_alias_region(uintptr_t *base, size_t *size);
void vamm_initialize_if_enabled(struct VammManager *manager);
bool vamm_is_enabled(struct VammManager *manager);

void query_process_regions(struct ProcessRegions *regions, uint32_t handle) {
    regions->excluded[0].base = query_info_or_abort(HorizonInfo_HeapAddress, handle, 0);
    regions->excluded[0].size = query_info_or_abort(HorizonInfo_HeapSize, handle, 0);
    regions->excluded[1].base = query_info_or_abort(HorizonInfo_AliasAddress, handle, 0);
    regions->excluded[1].size = query_info_or_abort(HorizonInfo_AliasSize, handle, 0);
    regions->aslr.base = query_info_or_abort(HorizonInfo_AslrAddress, handle, 0);
    regions->aslr.size = query_info_or_abort(HorizonInfo_AslrSize, handle, 0);
}

void construct_stack_address_allocator(void *storage) {
    uintptr_t begin = query_info_or_abort(HorizonInfo_StackAddress, HORIZON_CURRENT_PROCESS, 0);
    uintptr_t base = query_info_or_abort(HorizonInfo_StackAddress, HORIZON_CURRENT_PROCESS, 0);
    size_t size = query_info_or_abort(HorizonInfo_StackSize, HORIZON_CURRENT_PROCESS, 0);
    struct AddressSpaceAllocator *allocator = (void *)((unsigned char *)storage + 8);
    construct_address_space_allocator(allocator, begin, base + size, 0x10000, NULL, 0);
    allocator->vtable = sdk_allocator_vtable_slot + 2;
}

void construct_address_space_allocator(void *storage, uintptr_t begin, uintptr_t end, size_t guard_size,
                                       const struct AddressRegion *excluded, size_t count) {
    struct AddressSpaceAllocator *allocator = storage;
    allocator->vtable = sdk_address_space_base_vtable_slot + 2;
    construct_critical_section(&allocator->lock);
    allocator->excluded_count = 0;
    allocator->guard_pages = 0;
    allocator->first_page = 0;
    allocator->end_page = 0;
    if (begin == end)
        return;

    size_t guard = (guard_size + 0xfff) >> 12;
    allocator->guard_pages = guard;
    allocator->first_page = begin >> 12;
    allocator->end_page = (end >> 12) + guard;
    /* The callers pass the two embedded exclusion ranges or an empty array. */
    for (size_t i = 0; i < count; ++i) {
        if (excluded[i].size != 0) {
            size_t n = allocator->excluded_count++;
            allocator->excluded_begin[n] = (excluded[i].base >> 12) - guard;
            allocator->excluded_end[n] = ((excluded[i].base + excluded[i].size) >> 12) + guard;
        }
    }
}

void query_vamm_alias_region(uintptr_t *base, size_t *size) {
    uintptr_t address = query_info_or_abort(HorizonInfo_AliasAddress, HORIZON_CURRENT_PROCESS, 0);
    size_t full_size = query_info_or_abort(HorizonInfo_AliasSize, HORIZON_CURRENT_PROCESS, 0);
    size_t extra_size = query_info_or_abort(HorizonInfo_AliasExtraSize, HORIZON_CURRENT_PROCESS, 0);
    *base = address;
    *size = full_size - extra_size;
}

void construct_vamm_manager(void *storage) {
    struct VammManager *manager = storage;
    initialize_reader_writer_lock(manager->lock);
    manager->allocator = NULL;
    query_vamm_alias_region(&manager->range.base, &manager->range.size);
}

void initialize_virtual_address_memory(void) {
    vamm_initialize_if_enabled((void *)(sdk_os_manager_slot + 0x420));
}

void vamm_initialize_if_enabled(struct VammManager *manager) {
    acquire_write_lock(manager->lock);
    if (!manager->allocator) {
        uint64_t resource_size = 0;
        uint32_t result = svc_get_info(&resource_size, HorizonInfo_SystemResourceTotal, HORIZON_CURRENT_PROCESS, 0);
        if (!result && resource_size) {
            initialize_vamm_allocator(sdk_vamm_allocator, manager->range.base, manager->range.size);
            manager->allocator = sdk_vamm_allocator;
        }
    }
    release_write_lock(manager->lock);
}

bool is_virtual_address_memory_enabled(void) {
    return vamm_is_enabled((void *)(sdk_os_manager_slot + 0x420));
}

bool vamm_is_enabled(struct VammManager *manager) {
    (void)manager;
    uint64_t size = 0;
    return svc_get_info(&size, HorizonInfo_SystemResourceTotal, HORIZON_CURRENT_PROCESS, 0) == 0 && size != 0;
}
