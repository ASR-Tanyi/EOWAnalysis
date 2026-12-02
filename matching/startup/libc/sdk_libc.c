#include "../include/startup.h"

#include <string.h>

STARTUP_LOCAL extern unsigned char *sdk_libc_random_state_slot;

extern void *copy_aarch64(void *dst, const void *src, size_t size);
extern void run_quick_exit_callbacks(void);
extern _Noreturn void exit_immediately(int status);
void libc_init_hook(void);

int startup_isspace(int c) {
    return c == ' ' || (unsigned)c - '\t' < 5;
}

void *copy_device_bytes(void *dst, const void *src, size_t size) {
    return copy_aarch64(dst, src, size);
}

__attribute__((noinline)) void libc_init_hook(void) {}

void run_libc_init_hooks(void) {
    libc_init_hook();
    libc_init_hook();
    libc_init_hook();
}

void initialize_libc_random_state(const void *seed) {
    unsigned char *state = sdk_libc_random_state_slot;
    if (seed)
        memcpy(state, seed, sizeof(uint64_t));
    else
        *(uint64_t *)state = (uintptr_t)state * UINT64_C(1103515245);
    state[1] = 0;
}

_Noreturn void libc_quick_exit(int status) {
    run_quick_exit_callbacks();
    exit_immediately(status);
}
