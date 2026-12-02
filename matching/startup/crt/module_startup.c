#include "../include/rtld.h"

struct RelroArguments {
    uintptr_t start;
    uintptr_t lazy_end;
    uintptr_t end;
    const struct RtldModule *module;
    const void *metadata;
};

struct ExitEntry {
    void (*destroy)(void *);
    void *argument;
    const void *dso_handle;
};

/* The module's CRT supplies these GOT slots in the order used by its _init. */
STARTUP_LOCAL extern const uintptr_t crt_init_dso_arguments[21];
STARTUP_LOCAL extern const struct RelroArguments crt_relro_arguments;
STARTUP_LOCAL extern volatile uint32_t crt_init_state;
STARTUP_LOCAL extern StartupCallback const *crt_init_begin, *crt_init_end;
STARTUP_LOCAL extern StartupCallback const *crt_fini_begin, *crt_fini_end;
STARTUP_LOCAL extern const unsigned char crt_dso_handle[];
STARTUP_LOCAL extern const struct ExitEntry *crt_exit_begin, *crt_exit_end;
STARTUP_LOCAL extern volatile size_t crt_exit_count;

extern uint32_t init_dso(uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                         uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t,
                         uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t, uintptr_t);
extern void protect_relro(uintptr_t start, uintptr_t lazy_end, uintptr_t end,
                          const struct RtldModule *module, const void *metadata);

void module_init(void) {
    if (crt_init_state == 0) {
        const uintptr_t *a = crt_init_dso_arguments;
        crt_init_state = init_dso(a[10], a[11], a[12], a[13], a[14], a[15], a[17], a[18],
                                  a[20], a[19], a[9], a[16], a[8], a[7], a[6], a[5], a[4],
                                  a[3], a[2], a[1], a[0]);
        if (crt_init_state == 1)
            return;
    }

    const struct RelroArguments *r = &crt_relro_arguments;
    protect_relro(r->start, r->lazy_end, r->end, r->module, r->metadata);
    StartupCallback const *end = crt_init_end;
    for (StartupCallback const *p = crt_init_begin; p < end; ++p)
        (*p)();
}

__attribute__((noinline))
void finalize_module_atexit(const void *dso_handle, size_t start, size_t end) {
    const struct ExitEntry *entries = crt_exit_begin;
    size_t capacity = crt_exit_end - entries;
    if (end > capacity)
        end = capacity;
    while (end > start) {
        const struct ExitEntry *entry = entries + --end;
        size_t before = crt_exit_count;
        size_t after = before;
        if (entry->dso_handle == dso_handle) {
            entry->destroy(entry->argument);
            after = crt_exit_count;
        }
        finalize_module_atexit(dso_handle, before, after);
    }
}

void module_fini(void) {
    finalize_module_atexit(crt_dso_handle, 0, crt_exit_count);
    StartupCallback const *begin = crt_fini_begin;
    for (StartupCallback const *p = crt_fini_end; p > begin;)
        (*--p)();
}
