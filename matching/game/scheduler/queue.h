#pragma once

#include "job.h"

enum { CALLABLES_PER_BLOCK = 85 };

struct BlockDeque {
    void **allocation;
    void **begin;
    void **end;
    void **limit;
    size_t first;
    size_t size;
};

struct ThreadJobQueue {
    uintptr_t owner;
    struct BlockDeque jobs;
    uint64_t mutex;
    uint64_t condition;
    struct VoidFunction notify;
    uint32_t active;
};

extern void mutex_lock(void *) __asm__("_ZNSt3__15mutex4lockEv");
extern void mutex_unlock(void *) __asm__("_ZNSt3__15mutex6unlockEv");
extern void notify_all(void *) __asm__("_ZNSt3__118condition_variable10notify_allEv");
extern uintptr_t pthread_self(void);
extern int __cxa_thread_atexit(void (*destroy)(void *), void *object, const void *dso);
extern void f_70003578d0(struct BlockDeque *jobs);
extern void f_700274ba20(void *queue);
extern _Bool f_700274ba80(struct ThreadJobQueue *queue);
extern GAME_LOCAL const unsigned char thread_job_dso_handle[];

_Static_assert(offsetof(struct ThreadJobQueue, jobs.size) == 0x30, "queue size");
_Static_assert(offsetof(struct ThreadJobQueue, mutex) == 0x38, "queue mutex");
_Static_assert(offsetof(struct ThreadJobQueue, notify) == 0x50, "queue notifier");
_Static_assert(offsetof(struct ThreadJobQueue, active) == 0x80, "running job count");
_Static_assert(sizeof(struct ThreadJobQueue) == 0x90, "thread-local queue extent");

static inline void *deque_entry(const struct BlockDeque *deque, size_t index,
                                size_t entries_per_block, size_t entry_size) {
    unsigned char *block = deque->begin[index / entries_per_block];
    return block + index % entries_per_block * entry_size;
}

static inline struct VoidFunction *deque_at(const struct BlockDeque *jobs, size_t index) {
    return deque_entry(jobs, index, CALLABLES_PER_BLOCK, sizeof(struct VoidFunction));
}

static inline struct ThreadJobQueue *current_thread_job_queue(void) {
    unsigned char *thread = __builtin_thread_pointer();
    struct ThreadJobQueue *queue = (struct ThreadJobQueue *)(thread + 0x10);
    uint8_t *initialized = thread + 0xa0;
    if (!(*initialized & 1)) {
        uintptr_t owner = pthread_self();
        queue->owner = owner;
        queue->jobs = (struct BlockDeque){0};
        queue->mutex = 1;
        queue->condition = 1;
        queue->notify.target = NULL;
        queue->active = 0;
        __cxa_thread_atexit(f_700274ba20, queue, thread_job_dso_handle);
        *initialized = 1;
    }
    return queue;
}

static inline __attribute__((always_inline)) void append_queued_job(
    struct BlockDeque *jobs, struct SchedulerJobOwner *owner, const struct VoidCallableTable *table) {
    size_t capacity = jobs->begin == jobs->end ? 0 : (jobs->end - jobs->begin) * CALLABLES_PER_BLOCK - 1;
    if (jobs->first + jobs->size == capacity)
        f_70003578d0(jobs);
    struct VoidFunction *back = deque_at(jobs, jobs->first + jobs->size);
    struct QueuedJob *queued = (struct QueuedJob *)back->storage;
    *queued = (struct QueuedJob){{table}, &owner->job, &owner->control};
    back->target = &queued->callable;
    ++jobs->size;
}

static inline __attribute__((always_inline)) void post_thread_job(
    struct ThreadJobQueue *queue, struct SchedulerJobOwner *owner, const struct VoidCallableTable *table) {
    mutex_lock(&queue->mutex);
    retain_shared(&owner->control);
    append_queued_job(&queue->jobs, owner, table);
    mutex_unlock(&queue->mutex);

    notify_all(&queue->condition);
    struct VoidCallable *notify = queue->notify.target;
    if (notify)
        notify->table->invoke(notify);
    release_shared(&owner->control);
}
