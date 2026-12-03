#ifndef EOW_MATCHING_STARTUP_H
#define EOW_MATCHING_STARTUP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define STARTUP_LOCAL __attribute__((visibility("hidden")))

typedef void (*StartupCallback)(void);

#define HORIZON_CURRENT_PROCESS UINT32_C(0xffff8001)

enum HorizonInfo {
    HorizonInfo_CoreMask = 0,
    HorizonInfo_AliasAddress = 2,
    HorizonInfo_AliasSize = 3,
    HorizonInfo_HeapAddress = 4,
    HorizonInfo_HeapSize = 5,
    HorizonInfo_Entropy = 11,
    HorizonInfo_AslrAddress = 12,
    HorizonInfo_AslrSize = 13,
    HorizonInfo_StackAddress = 14,
    HorizonInfo_StackSize = 15,
    HorizonInfo_SystemResourceTotal = 16,
    HorizonInfo_AliasExtraSize = 28,
};

struct HorizonMemoryInfo {
    uintptr_t address;
    size_t size;
    uint32_t type;
    uint32_t attributes;
    uint32_t permissions;
    uint32_t ipc_refcount;
    uint32_t device_refcount;
    uint32_t padding;
};

struct StartupMemoryInfo {
    uint64_t total;
    uint64_t used;
    uint64_t fields[4];
    uint32_t last;
};

uint32_t svc_query_memory(struct HorizonMemoryInfo *info, uint32_t *page_info, uintptr_t address);
uint32_t svc_get_info(uint64_t *out, uint32_t id, uint32_t handle, uint64_t sub_id);
uint32_t svc_set_heap_size(uintptr_t *base, size_t size);
uint32_t svc_map_physical_memory(uintptr_t address, size_t size);
uint32_t svc_unmap_physical_memory(uintptr_t address, size_t size);
uint32_t svc_get_thread_priority(int32_t *priority, uint32_t handle);
uint32_t svc_get_thread_id(uint64_t *id, uint32_t handle);
uint32_t svc_arbitrate_lock(uint32_t owner, uint32_t *lock, uint32_t requester);
uint32_t svc_arbitrate_unlock(uint32_t *lock);
uint32_t svc_wait_process_wide_key(uint32_t *lock, uint32_t *key, uint32_t tag, int64_t timeout);
void svc_signal_process_wide_key(uint32_t *key, int32_t count);
void svc_exit_process(void);
uint32_t svc_set_memory_permission(uintptr_t address, size_t size, uint32_t permissions);
uint32_t svc_set_memory_attribute(uintptr_t address, size_t size, uint32_t mask, uint32_t attributes);
void svc_break(uint32_t reason, uintptr_t address, size_t size);
void svc_output_debug_string(const char *text, size_t size);

static inline unsigned char *horizon_tls(void) {
    unsigned char *tls;
    __asm__("mrs %0, tpidrro_el0" : "=r"(tls));
    return tls;
}

#endif
