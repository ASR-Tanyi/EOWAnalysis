#include "job.h"
#include "../state/registry.h"

enum { CALLABLES_PER_BLOCK = 85 };

struct CallableDeque {
    struct VoidFunction **allocation;
    struct VoidFunction **begin;
    struct VoidFunction **end;
    struct VoidFunction **limit;
    size_t first;
    size_t size;
};

struct ThreadJobQueue {
    uintptr_t owner;
    struct CallableDeque jobs;
    uint64_t mutex;
    uint64_t condition;
    struct VoidFunction notify;
    uint32_t active;
};

struct FrameQueueCallback {
    struct VoidCallable callable;
    unsigned char *context;
};

extern void mutex_lock(void *) __asm__("_ZNSt3__15mutex4lockEv");
extern void mutex_unlock(void *) __asm__("_ZNSt3__15mutex6unlockEv");
extern void notify_all(void *) __asm__("_ZNSt3__118condition_variable10notify_allEv");
extern void construct_void_promise(struct FutureState **)
    __asm__("_ZNSt3__17promiseIvEC1Ev");
extern uintptr_t pthread_self(void);
extern int __cxa_thread_atexit(void (*destroy)(void *), void *object, const void *dso);
extern void f_70003578d0(struct CallableDeque *jobs);

extern GAME_LOCAL const struct VoidCallableTable frame_queue_callback_table;
extern GAME_LOCAL const struct VoidCallableTable queued_thread_job_table;
extern GAME_LOCAL const unsigned char thread_job_dso_handle[];

_Static_assert(offsetof(struct ThreadJobQueue, jobs.size) == 0x30, "queue size");
_Static_assert(offsetof(struct ThreadJobQueue, mutex) == 0x38, "queue mutex");
_Static_assert(offsetof(struct ThreadJobQueue, notify) == 0x50, "queue notifier");
_Static_assert(offsetof(struct ThreadJobQueue, active) == 0x80, "running job count");
_Static_assert(sizeof(struct ThreadJobQueue) == 0x90, "thread-local queue extent");

static inline struct VoidFunction *deque_at(const struct CallableDeque *jobs, size_t index) {
    return &jobs->begin[index / CALLABLES_PER_BLOCK][index % CALLABLES_PER_BLOCK];
}

void f_7000331480(struct CallableDeque *jobs) {
    if (jobs->begin != jobs->end) {
        struct VoidFunction **block = jobs->begin + jobs->first / CALLABLES_PER_BLOCK;
        struct VoidFunction *entry = *block + jobs->first % CALLABLES_PER_BLOCK;
        struct VoidFunction *end = deque_at(jobs, jobs->first + jobs->size);
        while (entry != end) {
            destroy_void_function(entry);
            if (++entry == *block + CALLABLES_PER_BLOCK)
                entry = *++block;
        }
    }

    jobs->size = 0;
    if (jobs->begin != jobs->end) {
        while (jobs->end - jobs->begin > 2) {
            _ZdlPv(*jobs->begin);
            ++jobs->begin;
        }
        size_t blocks = jobs->end - jobs->begin;
        if (blocks == 1)
            jobs->first = CALLABLES_PER_BLOCK / 2;
        if (blocks == 2)
            jobs->first = CALLABLES_PER_BLOCK;
        for (struct VoidFunction **block = jobs->begin; block != jobs->end; ++block)
            _ZdlPv(*block);
        jobs->end = jobs->begin;
    }
    if (jobs->allocation)
        _ZdlPv(jobs->allocation);
}

_Bool f_700274ba80(struct ThreadJobQueue *queue) {
    struct VoidFunction pending;
    mutex_lock(&queue->mutex);
    if (!queue->jobs.size) {
        mutex_unlock(&queue->mutex);
        return 0;
    }

    struct VoidFunction *front = deque_at(&queue->jobs, queue->jobs.first);
    struct VoidCallable *target = front->target;
    if (target == inline_callable(front)) {
        pending.target = inline_callable(&pending);
        target->table->clone_inline(target, pending.target);
    } else {
        pending.target = target;
        if (target)
            front->target = NULL;
    }

    destroy_void_function(deque_at(&queue->jobs, queue->jobs.first));
    ++queue->jobs.first;
    --queue->jobs.size;
    if (queue->jobs.first >= 2 * CALLABLES_PER_BLOCK) {
        _ZdlPv(*queue->jobs.begin);
        ++queue->jobs.begin;
        queue->jobs.first -= CALLABLES_PER_BLOCK;
    }
    mutex_unlock(&queue->mutex);

    __atomic_fetch_add(&queue->active, 1, __ATOMIC_ACQ_REL);
    if (!pending.target)
        f_7000356aa0();
    pending.target->table->invoke(pending.target);
    __atomic_fetch_sub(&queue->active, 1, __ATOMIC_ACQ_REL);
    destroy_void_function(&pending);
    return 1;
}

void f_700274ba20(void *object) {
    struct ThreadJobQueue *queue = object;
    while (f_700274ba80(queue)) {
    }
    destroy_void_function(&queue->notify);
    f_7000331480(&queue->jobs);
}

void f_7000355018(struct FrameQueueCallback *callback) {
    _ZdlPv(callback);
}

struct FrameQueueCallback *f_700035501c(const struct FrameQueueCallback *source) {
    struct FrameQueueCallback *copy = _Znwm(sizeof(*copy));
    copy->callable.table = &frame_queue_callback_table;
    copy->context = source->context;
    return copy;
}

void f_7000355050(const struct FrameQueueCallback *source, struct FrameQueueCallback *copy) {
    copy->callable.table = &frame_queue_callback_table;
    copy->context = source->context;
}

void f_7000355068(struct FrameQueueCallback *callback) {
    (void)callback;
}

void f_700035506c(struct FrameQueueCallback *callback) {
    _ZdlPv(callback);
}

void f_7000355070(const struct FrameQueueCallback *callback) {
    f_700274ad00((struct RuntimeRegistry *)(callback->context + 0x38));

    unsigned char *thread = __builtin_thread_pointer();
    struct ThreadJobQueue *queue = (struct ThreadJobQueue *)(thread + 0x10);
    uint8_t *initialized = thread + 0xa0;
    if (!(*initialized & 1)) {
        uintptr_t owner = pthread_self();
        queue->owner = owner;
        queue->jobs = (struct CallableDeque){0};
        queue->mutex = 1;
        queue->condition = 1;
        queue->notify.target = NULL;
        queue->active = 0;
        __cxa_thread_atexit(f_700274ba20, queue, thread_job_dso_handle);
        *initialized = 1;
    }
    while (f_700274ba80(queue)) {
    }
}

void f_70005035b0(struct ThreadJobQueue *queue, const struct VoidFunction *function) {
    struct VoidFunction copy;
    struct VoidCallable *target = function->target;
    if (target == (const struct VoidCallable *)function->storage) {
        copy.target = inline_callable(&copy);
        target->table->clone_inline(target, copy.target);
    } else {
        copy.target = target ? target->table->clone_heap(target) : NULL;
    }

    struct SchedulerJobOwner *owner = _Znwm(sizeof(*owner));
    owner->control = (struct SharedControl){&scheduler_job_owner_table, 0};
    owner->weak_owners = 0;
    struct ThreadPayload *payload = _Znwm(sizeof(*payload));
    payload->body.table = &thread_payload_table;
    if (copy.target == inline_callable(&copy)) {
        payload->function.target = inline_callable(&payload->function);
        copy.target->table->clone_inline(copy.target, payload->function.target);
    } else {
        payload->function.target = copy.target;
        copy.target = NULL;
    }
    owner->job.work = &payload->body;
    construct_void_promise(&owner->job.promise);
    destroy_void_function(&copy);

    mutex_lock(&queue->mutex);
    retain_shared(&owner->control);
    struct CallableDeque *jobs = &queue->jobs;
    size_t capacity = jobs->begin == jobs->end ? 0 : (jobs->end - jobs->begin) * CALLABLES_PER_BLOCK - 1;
    if (jobs->first + jobs->size == capacity)
        f_70003578d0(jobs);
    struct VoidFunction *back = deque_at(jobs, jobs->first + jobs->size);
    struct QueuedJob *queued = (struct QueuedJob *)back->storage;
    *queued = (struct QueuedJob){{&queued_thread_job_table}, &owner->job, &owner->control};
    back->target = &queued->callable;
    ++jobs->size;
    mutex_unlock(&queue->mutex);

    notify_all(&queue->condition);
    struct VoidCallable *notify = queue->notify.target;
    if (notify)
        notify->table->invoke(notify);
    release_shared(&owner->control);
}
