#include "scheduler.h"

extern void get_scheduler_future(struct SchedulerFuture *)
    __asm__("_ZNSt3__16futureIvE3getEv");
extern GAME_LOCAL const struct SchedulerJobTable wait_completion_table;
extern GAME_LOCAL const struct VoidCallableTable queued_wait_completion_table;

void f_7000358164(struct SchedulerJobBody *body) {
    (void)body;
}

void f_7000358168(struct TaskWaitCallback *callback) {
    _ZdlPv(callback);
}

void f_700035816c(const struct TaskWaitCallback *source, struct TaskWaitCallback *copy) {
    copy->body.table = &task_wait_table;
    __builtin_memcpy(&copy->tasks, &source->tasks, sizeof(*copy) - sizeof(copy->body));
}

void f_700035818c(struct TaskWaitCallback *callback) {
    (void)callback;
}

void f_7000358190(struct TaskWaitCallback *callback) {
    _ZdlPv(callback);
}

void f_70003581a0(const struct TaskWaitCallback *callback) {
    for (struct TaskHashNode *entry = callback->tasks->first; entry; entry = entry->next) {
        struct ScheduledTask *task = (struct ScheduledTask *)entry;
        if (task->future.state)
            get_scheduler_future(&task->future);
    }

    struct ThreadJobQueue *queue = callback->waiting_thread;
    uint8_t *finished = callback->finished;
    struct SchedulerJobOwner *owner = _Znwm(sizeof(*owner));
    initialize_job_owner(owner);
    struct WaitCompletion *completion = (struct WaitCompletion *)owner->job.storage;
    completion->body.table = &wait_completion_table;
    completion->finished = finished;
    owner->job.work = &completion->body;
    construct_void_promise(&owner->job.promise);
    post_thread_job(queue, owner, &queued_wait_completion_table);
}

void f_7000358624(struct WaitCompletion *completion) {
    _ZdlPv(completion);
}

void f_7000358628(const struct WaitCompletion *source, struct WaitCompletion *copy) {
    copy->body.table = &wait_completion_table;
    __builtin_memcpy(&copy->finished, &source->finished, sizeof(*copy) - sizeof(copy->body));
}

void f_7000358640(struct WaitCompletion *completion) {
    (void)completion;
}

void f_7000358644(struct WaitCompletion *completion) {
    _ZdlPv(completion);
}
