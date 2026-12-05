#pragma once

#include <stddef.h>
#include <stdint.h>

#define GAME_LOCAL __attribute__((visibility("hidden")))

extern void _ZdlPv(void *object);
extern void *_Znwm(size_t size) __attribute__((malloc));
extern _Noreturn void f_7000356aa0(void);
extern void f_7000359dc0(void *root, void *node);

struct SharedControl {
    const struct SharedControlTable *table;
    int64_t owners;
};

struct SharedControlTable {
    void (*destroy)(struct SharedControl *);
    void (*delete_control)(struct SharedControl *);
    void (*delete_managed)(struct SharedControl *);
};

extern void release_weak(struct SharedControl *)
    __asm__("_ZNSt3__119__shared_weak_count14__release_weakEv");

static inline void retain_shared(struct SharedControl *control) {
    if (control)
        __atomic_fetch_add(&control->owners, 1, __ATOMIC_RELAXED);
}

static inline __attribute__((always_inline)) void release_shared(struct SharedControl *control) {
    if (control && __atomic_fetch_sub(&control->owners, 1, __ATOMIC_ACQ_REL) == 0) {
        control->table->delete_managed(control);
        release_weak(control);
    }
}
