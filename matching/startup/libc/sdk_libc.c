#include "../include/startup.h"

#include <string.h>

STARTUP_LOCAL extern unsigned char *sdk_libc_random_state_slot;

struct QuickExitRegistry {
    int32_t count;
    uint32_t lock;
    StartupCallback callbacks[];
};

STARTUP_LOCAL extern struct QuickExitRegistry sdk_quick_exit_registry;

extern void *copy_aarch64(void *dst, const void *src, size_t size);
extern void run_quick_exit_callbacks(void);
extern _Noreturn void exit_immediately(int status);
extern _Noreturn void exit_libc_process(int status);
extern _Noreturn void nnos_exit_process(void);
extern void sdk_mutex_lock(void *lock);
extern void sdk_mutex_unlock(void *lock);
void lock_quick_exit_callbacks(uint32_t *lock);
void unlock_quick_exit_callbacks(uint32_t *lock);
void lock_libc_mutex(uint32_t *lock);
void unlock_libc_mutex(uint32_t *lock);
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

void run_quick_exit_callbacks(void) {
    struct QuickExitRegistry *registry = &sdk_quick_exit_registry;
    uint32_t *lock = &registry->lock;
    lock_quick_exit_callbacks(lock);
    while (registry->count > 0) {
        StartupCallback callback = registry->callbacks[--registry->count];
        unlock_quick_exit_callbacks(lock);
        callback();
        lock_quick_exit_callbacks(lock);
    }
    /* Leave registration locked until _Exit terminates the process. */
}

void lock_quick_exit_callbacks(uint32_t *lock) {
    lock_libc_mutex(lock);
}

void unlock_quick_exit_callbacks(uint32_t *lock) {
    unlock_libc_mutex(lock);
}

void lock_libc_mutex(uint32_t *lock) {
    sdk_mutex_lock(lock);
}

void unlock_libc_mutex(uint32_t *lock) {
    sdk_mutex_unlock(lock);
}

_Noreturn void exit_immediately(int status) {
    exit_libc_process(status);
}

_Noreturn void exit_libc_process(int status) {
    (void)status;
    nnos_exit_process();
}
