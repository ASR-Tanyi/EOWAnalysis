#pragma once

#include "../abi.h"

struct VoidCallable {
    const struct VoidCallableTable *table;
};

struct VoidCallableTable {
    unsigned char destructor_slots[0x10];
    struct VoidCallable *(*clone_heap)(const struct VoidCallable *);
    void (*clone_inline)(const struct VoidCallable *, struct VoidCallable *);
    void (*destroy_inline)(struct VoidCallable *);
    void (*destroy_heap)(struct VoidCallable *);
    void (*invoke)(struct VoidCallable *);
};

struct VoidFunction {
    _Alignas(16) unsigned char storage[0x20];
    struct VoidCallable *target;
};

_Static_assert(offsetof(struct VoidFunction, target) == 0x20, "erased callable target");
_Static_assert(sizeof(struct VoidFunction) == 0x30, "erased callable stride");

static inline struct VoidCallable *inline_callable(struct VoidFunction *function) {
    return (struct VoidCallable *)function->storage;
}

static inline void destroy_void_function(struct VoidFunction *function) {
    struct VoidCallable *storage = inline_callable(function);
    struct VoidCallable *target = function->target;
    if (target == storage)
        storage->table->destroy_inline(storage);
    else if (target)
        target->table->destroy_heap(target);
}
