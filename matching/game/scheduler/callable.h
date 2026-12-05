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

static inline void copy_void_function(struct VoidFunction *destination, const struct VoidFunction *source) {
    struct VoidCallable *target = source->target;
    if (!target) {
        destination->target = NULL;
    } else if (target == (const struct VoidCallable *)source->storage) {
        destination->target = inline_callable(destination);
        source->target->table->clone_inline(source->target, inline_callable(destination));
    } else {
        destination->target = target->table->clone_heap(target);
    }
}

static inline void move_void_function(struct VoidFunction *destination, struct VoidFunction *source) {
    struct VoidCallable *target = source->target;
    if (!target) {
        destination->target = NULL;
    } else if (target == inline_callable(source)) {
        destination->target = inline_callable(destination);
        target->table->clone_inline(inline_callable(source), inline_callable(destination));
    } else {
        destination->target = target;
        source->target = NULL;
    }
}

static inline void destroy_void_function(struct VoidFunction *function) {
    struct VoidCallable *storage = inline_callable(function);
    struct VoidCallable *target = function->target;
    if (target == storage)
        storage->table->destroy_inline(storage);
    else if (target)
        target->table->destroy_heap(target);
}

static inline __attribute__((always_inline)) void swap_callable_storage(
    struct VoidFunction *left, struct VoidFunction *right) {
    if (right == left)
        return;
    struct VoidCallable *left_value = left->target;
    struct VoidCallable *right_value = right->target;
    struct VoidCallable *left_inline = inline_callable(left);
    struct VoidCallable *right_inline = inline_callable(right);

    if (left_value == left_inline) {
        if (right_value == right_inline) {
            _Alignas(16) unsigned char storage[0x20];
            struct VoidCallable *temporary = (struct VoidCallable *)storage;
            left_inline->table->clone_inline(left_inline, temporary);
            left->target->table->destroy_inline(left->target);
            left->target = NULL;
            right->target->table->clone_inline(right->target, left_inline);
            right->target->table->destroy_inline(right->target);
            right->target = NULL;
            left->target = left_inline;
            temporary->table->clone_inline(temporary, right_inline);
            temporary->table->destroy_inline(temporary);
        } else {
            left_inline->table->clone_inline(left_inline, right_inline);
            left->target->table->destroy_inline(left->target);
            left->target = right->target;
        }
        right->target = right_inline;
    } else if (right_value == right_inline) {
        right_inline->table->clone_inline(right_inline, left_inline);
        right->target->table->destroy_inline(right->target);
        right->target = left->target;
        left->target = left_inline;
    } else {
        left->target = right_value;
        right->target = left_value;
    }
}
