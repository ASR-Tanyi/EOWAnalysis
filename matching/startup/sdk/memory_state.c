#include "os.h"

extern void set_memory_permission_impl(uintptr_t address, size_t size, uint32_t permission);
extern void set_memory_attribute_impl(uintptr_t address, size_t size, uint32_t attribute);

void set_memory_permission(uintptr_t address, size_t size, uint32_t permission) {
    set_memory_permission_impl(address, size, permission);
}

void set_memory_attribute(uintptr_t address, size_t size, uint32_t attribute) {
    set_memory_attribute_impl(address, size, attribute);
}

void set_memory_permission_impl(uintptr_t address, size_t size, uint32_t permission) {
    if (permission != 0 && permission != 1 && permission != 3)
        abort_without_message();
    while (size) {
        struct HorizonMemoryInfo info;
        uint32_t page_info = 0;
        uint32_t result = svc_query_memory(&info, &page_info, address);
        if (result)
            abort_with_result(&result);
        size_t span = info.address + info.size - address;
        if (span > size)
            span = size;
        if (info.permissions != permission) {
            result = svc_set_memory_permission(address, span, permission);
            if (result)
                abort_with_result(&result);
        }
        address += span;
        size -= span;
    }
}

void set_memory_attribute_impl(uintptr_t address, size_t size, uint32_t attribute) {
    if (attribute > 1)
        unexpected_default();
    const uint32_t uncached = 8;
    uint32_t target = attribute ? uncached : 0;
    while (size) {
        struct HorizonMemoryInfo info;
        uint32_t page_info = 0;
        uint32_t result = svc_query_memory(&info, &page_info, address);
        if (result)
            abort_with_result(&result);
        size_t span = info.address + info.size - address;
        if (span > size)
            span = size;
        if (info.attributes != target) {
            result = svc_set_memory_attribute(address, span, uncached, target);
            if (result)
                abort_with_result(&result);
        }
        address += span;
        size -= span;
    }
}
