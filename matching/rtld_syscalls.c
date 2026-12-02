#include "rtld.h"

uint32_t svc_set_memory_permission(uintptr_t address, size_t size, uint32_t permissions) {
    register uintptr_t x0 __asm__("x0") = address;
    register size_t x1 __asm__("x1") = size;
    register uint32_t w2 __asm__("w2") = permissions;
    __asm__ volatile("svc #0x02" : "+r"(x0) : "r"(x1), "r"(w2) : "memory", "cc");
    return (uint32_t)x0;
}

uint32_t svc_set_memory_attribute(uintptr_t address, size_t size, uint32_t mask, uint32_t attributes) {
    register uintptr_t x0 __asm__("x0") = address;
    register size_t x1 __asm__("x1") = size;
    register uint32_t w2 __asm__("w2") = mask;
    register uint32_t w3 __asm__("w3") = attributes;
    __asm__ volatile("svc #0x03" : "+r"(x0) : "r"(x1), "r"(w2), "r"(w3) : "memory", "cc");
    return (uint32_t)x0;
}

uint32_t svc_query_memory(struct RtldMemoryInfo *info, uint32_t *page_info, uintptr_t address) {
    uint32_t *volatile saved_page_info = page_info;
    register uintptr_t x0 __asm__("x0") = (uintptr_t)info;
    register uintptr_t x1 __asm__("x1") = (uintptr_t)page_info;
    register uintptr_t x2 __asm__("x2") = address;
    __asm__ volatile("svc #0x06" : "+r"(x0), "+r"(x1) : "r"(x2) : "memory", "cc");
    *saved_page_info = (uint32_t)x1;
    return (uint32_t)x0;
}

uint32_t svc_get_info(uint64_t *out, uint32_t id, uint32_t handle, uint64_t sub_id) {
    uint64_t *volatile saved_out = out;
    register uintptr_t x0 __asm__("x0") = (uintptr_t)out;
    register uint64_t x1 __asm__("x1") = id;
    register uint32_t w2 __asm__("w2") = handle;
    register uint64_t x3 __asm__("x3") = sub_id;
    __asm__ volatile("svc #0x29" : "+r"(x0), "+r"(x1) : "r"(w2), "r"(x3) : "memory", "cc");
    *saved_out = x1;
    return (uint32_t)x0;
}

void svc_break(uint32_t reason, uintptr_t address, size_t size) {
    register uint32_t w0 __asm__("w0") = reason;
    register uintptr_t x1 __asm__("x1") = address;
    register size_t x2 __asm__("x2") = size;
    __asm__ volatile("svc #0x26" : "+r"(w0) : "r"(x1), "r"(x2) : "memory", "cc");
}

void svc_output_debug_string(const char *text, size_t size) {
    register uintptr_t x0 __asm__("x0") = (uintptr_t)text;
    register size_t x1 __asm__("x1") = size;
    __asm__ volatile("svc #0x27" : "+r"(x0) : "r"(x1) : "memory", "cc");
}

void svc_return_from_exception(uint32_t result) {
    register uint32_t w0 __asm__("w0") = result;
    __asm__ volatile("svc #0x28" : "+r"(w0) : : "memory", "cc");
}

void report_loader_failure(const char *message) {
    svc_output_debug_string(message, c_string_length(message));
    svc_break(0, 0, 0);
}
