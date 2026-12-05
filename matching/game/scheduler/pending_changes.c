#include "scheduler.h"

enum { CHANGES_PER_BLOCK = 51 };

struct RemovedTask {
    struct VoidFunction function;
    struct SchedulerFuture future;
};

extern void f_7000355830(struct Scheduler *, const int32_t *, struct VoidFunction *, uint32_t);
extern void f_7000359970(struct RemovedTask *, struct Scheduler *, const int32_t *);
extern void f_70003320e0(struct TaskGroup *root);

_Static_assert(offsetof(struct RemovedTask, future) == 0x30, "removed task future");

static inline struct SchedulerChange *front_change(const struct SchedulerChangeDeque *changes) {
    return &changes->begin[changes->first / CHANGES_PER_BLOCK][changes->first % CHANGES_PER_BLOCK];
}

void f_7000359378(struct SchedulerChangeCallback *callback) {
    _ZdlPv(callback);
}

struct SchedulerChangeCallback *f_700035937c(const struct SchedulerChangeCallback *source) {
    struct SchedulerChangeCallback *copy = _Znwm(sizeof(*copy));
    copy->callable.table = &scheduler_change_table;
    copy->scheduler = source->scheduler;
    return copy;
}

void f_70003593b0(const struct SchedulerChangeCallback *source, struct SchedulerChangeCallback *copy) {
    copy->callable.table = &scheduler_change_table;
    copy->scheduler = source->scheduler;
}

void f_70003593c8(struct SchedulerChangeCallback *callback) {
    (void)callback;
}

void f_70003593cc(struct SchedulerChangeCallback *callback) {
    _ZdlPv(callback);
}

void f_70003593d0(const struct SchedulerChangeCallback *callback) {
    struct Scheduler *scheduler = callback->scheduler;
    struct SchedulerChangeDeque *changes = &scheduler->changes;

    for (;;) {
        struct SchedulerChange pending;
        pending.id = 0;
        pending.function.target = NULL;
        pending.group = 0;
        pending.kind = NO_CHANGE;

        mutex_lock(&scheduler->change_mutex);
        if (!changes->size) {
            mutex_unlock(&scheduler->change_mutex);
            break;
        }

        const struct SchedulerChange *front = front_change(changes);
        pending.id = front->id;
        struct VoidFunction copied;
        copy_void_function(&copied, &front->function);
        swap_callable_storage(&copied, &pending.function);
        destroy_void_function(&copied);
        pending.group = front->group;
        pending.kind = front->kind;
        destroy_void_function(&front_change(changes)->function);
        ++changes->first;
        --changes->size;
        if (changes->first >= 2 * CHANGES_PER_BLOCK) {
            _ZdlPv(*changes->begin);
            ++changes->begin;
            changes->first -= CHANGES_PER_BLOCK;
        }
        mutex_unlock(&scheduler->change_mutex);

        switch (pending.kind) {
        case INSERT_TASK: {
            struct VoidFunction insertion;
            move_void_function(&insertion, &pending.function);
            f_7000355830(scheduler, &pending.id, &insertion, pending.group);
            destroy_void_function(&insertion);
            break;
        }
        case REMOVE_TASK: {
            struct RemovedTask removed;
            f_7000359970(&removed, scheduler, &pending.id);
            destroy_scheduler_future(&removed.future);
            destroy_void_function(&removed.function);
            break;
        }
        case CLEAR_TASKS:
            mutex_lock(&scheduler->group_mutex);
            f_70003320e0(scheduler->root);
            scheduler->first = (struct TaskGroup *)&scheduler->root;
            scheduler->root = NULL;
            scheduler->group_count = 0;
            mutex_unlock(&scheduler->group_mutex);
            break;
        case CHANGE_TASK_GROUP: {
            uint32_t group = pending.group;
            struct RemovedTask removed;
            struct VoidFunction insertion;
            f_7000359970(&removed, scheduler, &pending.id);
            move_void_function(&insertion, &removed.function);
            f_7000355830(scheduler, &pending.id, &insertion, group);
            destroy_void_function(&insertion);
            destroy_scheduler_future(&removed.future);
            destroy_void_function(&removed.function);
            break;
        }
        }

        destroy_void_function(&pending.function);
    }
    __atomic_store_n(&scheduler->active, 0, __ATOMIC_RELEASE);
}
