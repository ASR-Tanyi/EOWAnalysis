#include "../include/rtld.h"
#include "os.h"

enum {
    MODULE_BIND_NOW = 4,
    MODULE_UNRESOLVED = 8,
    MEMORY_READ = 1,
    MEMORY_PERMISSION_LOCKED = 0x10,
};

STARTUP_LOCAL extern struct RtldModule **sdk_auto_module_list_slot;

void protect_relro(uintptr_t start, uintptr_t lazy_end, uintptr_t end,
                   const struct RtldModule *module, const void *metadata) {
    (void)metadata;
    if (module->auxiliary)
        return;

    uint8_t flags = module->flags;
    uintptr_t read_only_end = flags & MODULE_BIND_NOW ? end : lazy_end;
    if ((flags & (MODULE_BIND_NOW | MODULE_UNRESOLVED)) != MODULE_UNRESOLVED && start != read_only_end) {
        size_t size = read_only_end - start;
        uint32_t result = svc_set_memory_permission(start, size, MEMORY_READ);
        if (result)
            abort_with_result(&result);
        result = svc_set_memory_attribute(start, size, MEMORY_PERMISSION_LOCKED, MEMORY_PERMISSION_LOCKED);
        if (result)
            abort_with_result(&result);
    }

    struct RtldModule *head = *sdk_auto_module_list_slot;
    if (head) {
        uint32_t count = 0;
        for (struct RtldModule *m = head->next; m != head; m = m->next)
            ++count;
        if (count == 1)
            return;
    }

    flags = module->flags;
    uintptr_t attribute_start = flags & MODULE_UNRESOLVED ? start : lazy_end;
    if (!(flags & MODULE_BIND_NOW) && attribute_start != end) {
        uint32_t result = svc_set_memory_attribute(attribute_start, end - attribute_start,
                                                   MEMORY_PERMISSION_LOCKED, MEMORY_PERMISSION_LOCKED);
        if (result)
            abort_with_result(&result);
    }
}
