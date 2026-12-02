#include "os.h"

#include <string.h>

STARTUP_LOCAL extern uintptr_t *sdk_boot_parameter_slot;
STARTUP_LOCAL extern uint64_t sdk_cached_non_heap_usage;

extern void construct_rng_manager(void *storage);
extern void construct_thread_manager(void *storage);
extern void construct_tls_manager(void *storage);
extern void query_memory_info(struct StartupMemoryInfo *out);
extern void set_host_argc(int count);
extern void set_host_argv(char **values);
extern void set_user_exception_handler(void (*callback)(void *), void *stack, size_t stack_size, void *info);
extern int startup_isspace(int ch);

static void read_host_arguments(uintptr_t argument_region) {
    uintptr_t aligned = (argument_region + 7) & ~(uintptr_t)7;
    const uint32_t *header = (const uint32_t *)aligned;
    char *cursor = (char *)(aligned + 0x20);
    char *end = cursor + (int32_t)header[1];
    char *out = end;
    uintptr_t vector_address = ((uintptr_t)end + (int32_t)header[1] + 9) & ~(uintptr_t)7;
    char **argv = (char **)vector_address;
    int64_t capacity = (int32_t)(header[0] + argument_region - vector_address) >> 3;
    int argc = 0;

    while (cursor < end) {
        while (cursor < end && startup_isspace((unsigned char)*cursor))
            ++cursor;
        if (cursor == end || argc >= capacity)
            break;

        bool quoted = *cursor == '"';
        if (quoted)
            ++cursor;
        const char *start = cursor;
        while (cursor < end) {
            if (quoted ? *cursor == '"' : startup_isspace((unsigned char)*cursor))
                break;
            ++cursor;
        }
        size_t length = cursor - start;
        argv[argc++] = out;
        memcpy(out, start, length);
        out += length;
        *out++ = '\0';
        if (quoted && cursor < end)
            ++cursor;
    }
    *out = '\0';
    argv[argc] = NULL;
    set_host_argc(argc);
    set_host_argv(argv);
}

void nnosInitialize(uintptr_t boot_parameter, uintptr_t argument_region) {
    *sdk_boot_parameter_slot = boot_parameter;
    unsigned char *storage = sdk_os_manager_slot;
    memset(storage, 0, 0x470);

    construct_rng_manager(storage);
    struct ProcessRegions *regions = (void *)(storage + 0x18);
    query_process_regions(regions, HORIZON_CURRENT_PROCESS);
    construct_address_space_allocator(storage + 0x48, regions->aslr.base, regions->aslr.base + regions->aslr.size,
                                      0x4000, regions->excluded, 2);
    *(const uintptr_t **)(storage + 0x48) = sdk_allocator_vtable_slot + 2;
    construct_stack_address_allocator(storage + 0x98);
    construct_thread_manager(storage + 0xf0);
    construct_tls_manager(storage + 0x2e0);

    uintptr_t *list = (uintptr_t *)(storage + 0x408);
    list[-1] = 0;
    list[-2] = 0;
    list[-3] = 0;
    list[0] = (uintptr_t)list;
    list[1] = (uintptr_t)list;
    construct_critical_section((void *)(storage + 0x418));
    construct_critical_section((void *)(storage + 0x41c));
    construct_vamm_manager(storage + 0x420);

    struct StartupMemoryInfo summary;
    query_memory_info(&summary);
    struct HorizonMemoryInfo mapping;
    uint32_t page_info = 0;
    if (svc_query_memory(&mapping, &page_info, argument_region) == 0 && mapping.type == 3)
        read_host_arguments(argument_region);
    set_user_exception_handler(NULL, NULL, 0, NULL);
}

void query_memory_debug_impl(struct StartupMemoryInfo *out) {
    const uint32_t process = (uint32_t)-0x7fff;
    uint64_t value = 0;
    uint32_t result = svc_get_info(&value, 0x16, process, 0);
    if (result)
        abort_with_result(&result);
    uint64_t used = value;
    result = svc_get_info(&value, 0x15, process, 0);
    if (result)
        abort_with_result(&result);
    const unsigned char *storage = sdk_os_manager_slot;
    uint64_t non_heap = sdk_cached_non_heap_usage;
    if (!non_heap) {
        non_heap = used - (*(const uint64_t *)(storage + 0x3f8) + *(const uint64_t *)(storage + 0x150));
        sdk_cached_non_heap_usage = non_heap;
    }
    out->total = value;
    out->used = used;
    out->fields[2] = non_heap;
    out->fields[0] = *(const uint64_t *)(storage + 0x3f8);
    out->fields[1] = *(const uint64_t *)(storage + 0x400);
    out->fields[3] = *(const uint64_t *)(storage + 0x2d0);
    out->last = *(const uint32_t *)(storage + 0x2d8);
}

extern void query_memory_info_impl(struct StartupMemoryInfo *out);

void query_memory_info(struct StartupMemoryInfo *out) {
    query_memory_info_impl(out);
}
