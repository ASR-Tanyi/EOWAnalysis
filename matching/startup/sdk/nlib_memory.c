#include "os.h"
#include "tls_heap.h"

#include <errno.h>

struct NlibMemoryMode {
    uint8_t virtual_enabled;
    uint32_t once;
};

STARTUP_LOCAL extern struct NlibMemoryMode sdk_nlib_memory_mode;
STARTUP_LOCAL extern uint32_t sdk_nlib_error_once;
STARTUP_LOCAL extern uint32_t sdk_nlib_error_slot;
STARTUP_LOCAL extern const uint32_t sdk_nlib_error_table[5];

void initialize_nlib_memory_mode(void) {
    sdk_nlib_memory_mode.virtual_enabled = is_virtual_address_memory_enabled();
}

void initialize_nlib_error_slot(void) {
    allocate_application_tls_slot(&sdk_nlib_error_slot, NULL);
}

int convert_nlib_memory_error(uint32_t result) {
    run_pthread_once(&sdk_nlib_error_once, initialize_nlib_error_slot);
    uint32_t code = result & 0x3fffff;
    set_tls_value(sdk_nlib_error_slot, code);

    if ((code & 0x1ff) == 2) {
        unsigned description = code >> 9;
        if (((description & ~1u) - 30) < 16)
            return ENOSPC;
        unsigned group = description & ~3u;
        if (group - 2000 < 1000 || group - 3500 < 500)
            return EPERM;
        if (group - 3200 < 300)
            return ENOMEM;
        unsigned entry = description - 3001;
        if (entry < 5 && entry != 3)
            return (int)sdk_nlib_error_table[entry];
    }

    if (code - 0x3c02 < 0x10)
        return ENOSPC;
    switch (code) {
    case 0x202: case 0x7d202: case 0x7d402:
        return ENOENT;
    case 0x402: case 0x7802: case 0x177602: case 0x177802:
        return EEXIST;
    case 0x1002:
        return ENOTEMPTY;
    case 0x203: case 0x274:
        return EPERM;
    case 0x1003: case 0x1203: case 0x3f403: case 0x64274: case 0x190002:
        return ENOMEM;
    case 0x6402: case 0x1803: case 0x1a03:
        return ENOTSUP;
    case 0x74: case 0xe03: case 0x2f5a02: case 0x2f5c02:
        return EINVAL;
    case 0x3e803:
        return EMFILE;
    case 0x803:
        return EBUSY;
    case 0xa03:
        return EDEADLK;
    case 0xc03:
        return EFAULT;
    case 0x3ea03:
        return EBADF;
    case 0x3f203:
        return ENFILE;
    case 0xe02:
        return EAGAIN;
    case 0x403:
        return EACCES;
    case 0x603:
        return 0x38;
    case 0x1403:
        return EOVERFLOW;
    case 0x1603:
        return ETIMEDOUT;
    default:
        return EIO;
    }
}

static size_t round_size(size_t size, size_t alignment) {
    return (size + alignment - 1) & ~(alignment - 1);
}

int nlib_virtual_alloc(uintptr_t *address, size_t size) {
    if (size > INT64_MAX)
        return EINVAL;
    run_pthread_once(&sdk_nlib_memory_mode.once, initialize_nlib_memory_mode);
    uintptr_t base = 0;
    if (sdk_nlib_memory_mode.virtual_enabled) {
        if (allocate_address_region(&base, round_size(size, TlsHeapPageSize)))
            return ENOMEM;
    } else {
        size = round_size(size, 0x200000);
        uint32_t result = allocate_memory_block(&base, size);
        if (result)
            return convert_nlib_memory_error(result);
        set_memory_permission(base, size, 0);
    }
    *address = base;
    return 0;
}

int nlib_virtual_free(uintptr_t address, size_t size) {
    if (!size)
        return EINVAL;
    run_pthread_once(&sdk_nlib_memory_mode.once, initialize_nlib_memory_mode);
    if (!sdk_nlib_memory_mode.virtual_enabled) {
        free_memory_block(address, round_size(size, 0x200000));
        return 0;
    }
    uint32_t result = free_address_region(address);
    if (!result)
        return 0;
    switch (result & 0x3fffff) {
    case 0x803: return EAGAIN;
    case 0xe03: return EINVAL;
    case 0x1203: return ENOMEM;
    default: return EIO;
    }
}

int nlib_physical_alloc(uintptr_t address, size_t size, uint32_t permissions) {
    uintptr_t begin = address & ~(uintptr_t)(TlsHeapPageSize - 1);
    uintptr_t end = round_size(address + size, TlsHeapPageSize);
    if (end <= begin)
        return 0;
    size_t pages = end - begin;
    unsigned permission = permissions & 3;
    run_pthread_once(&sdk_nlib_memory_mode.once, initialize_nlib_memory_mode);
    if (sdk_nlib_memory_mode.virtual_enabled) {
        uint32_t result = allocate_memory_pages(begin, pages);
        if (result) {
            switch (result & 0x3fffff) {
            case 0xe03: return EINVAL;
            case 0x1003: case 0x1203: return ENOMEM;
            default: return EIO;
            }
        }
        if (permission == 3)
            return 0;
    }
    set_memory_permission(begin, pages, permission);
    return 0;
}
