#include "queue.h"
#include "../state/registry.h"

struct FrameQueueCallback {
    struct VoidCallable callable;
    unsigned char *context;
};

extern GAME_LOCAL const struct VoidCallableTable frame_queue_callback_table;
extern GAME_LOCAL const struct VoidCallableTable queued_thread_job_table;

void f_7000331480(struct BlockDeque *jobs) {
    if (jobs->begin != jobs->end) {
        void **block = jobs->begin + jobs->first / CALLABLES_PER_BLOCK;
        struct VoidFunction *entry = (struct VoidFunction *)*block + jobs->first % CALLABLES_PER_BLOCK;
        struct VoidFunction *end = deque_at(jobs, jobs->first + jobs->size);
        while (entry != end) {
            destroy_void_function(entry);
            if (++entry == (struct VoidFunction *)*block + CALLABLES_PER_BLOCK)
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
        for (void **block = jobs->begin; block != jobs->end; ++block)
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

    struct ThreadJobQueue *queue = current_thread_job_queue();
    while (f_700274ba80(queue)) {
    }
}

void f_70005035b0(struct ThreadJobQueue *queue, const struct VoidFunction *function) {
    struct VoidFunction copy;
    copy_void_function(&copy, function);

    struct SchedulerJobOwner *owner = _Znwm(sizeof(*owner));
    initialize_job_owner(owner);
    struct ThreadPayload *payload = _Znwm(sizeof(*payload));
    payload->body.table = &thread_payload_table;
    move_void_function(&payload->function, &copy);
    owner->job.work = &payload->body;
    construct_void_promise(&owner->job.promise);
    destroy_void_function(&copy);

    post_thread_job(queue, owner, &queued_thread_job_table);
}
