#include "job.h"

struct WorkerService {
    unsigned char unknown[0x3a0];
    volatile uint8_t busy[2];
};

struct WorkerManager {
    unsigned char unknown[0x50];
    unsigned char condition[0x10];
    uint8_t update_requested;
};

struct WorkerTask {
    const void *table;
    const struct WorkerService *service;
};

extern struct WorkerManager *f_70003458b0(void);
extern void notify_all(void *condition)
    __asm__("_ZNSt3__118condition_variable10notify_allEv");

void f_7000352080(const struct WorkerTask *task) {
    unsigned busy = task->service->busy[0];
    busy |= task->service->busy[1];
    if (busy)
        return;
    struct WorkerManager *manager = f_70003458b0();
    manager->update_requested = 1;
    notify_all(manager->condition);
}

extern GAME_LOCAL const char bad_function_call_text[];
extern GAME_LOCAL const char future_error_text[];
extern _Noreturn void verbose_abort(const char *message, ...)
    __asm__("_ZNSt3__122__libcpp_verbose_abortEPKcz");

_Noreturn void f_7000356aa0(void) {
    verbose_abort(bad_function_call_text);
}

_Noreturn __attribute__((noinline)) void f_7000358150(void) {
    verbose_abort(future_error_text);
}

void f_7000359358(const struct ThreadPayload *payload) {
    struct VoidCallable *callable = payload->function.target;
    if (!callable)
        f_7000356aa0();
    callable->table->invoke(callable);
}

void f_7000358648(const struct WaitCompletion *completion) {
    __atomic_store_n(completion->finished, 1, __ATOMIC_RELEASE);
}

struct NotificationPayload {
    const void *table;
    void (*run)(void *);
    void *argument;
};

void f_7002746a24(const struct NotificationPayload *payload) {
    payload->run(payload->argument);
}

struct SchedulerJobTable {
    unsigned char unknown[0x18];
    void (*destroy_inline)(struct SchedulerJobBody *);
    void (*destroy_heap)(struct SchedulerJobBody *);
    void (*invoke)(struct SchedulerJobBody *);
};

struct FutureState {
    unsigned char unknown[0x10];
    void *exception;
    unsigned char unknown_18[0x10];
    uint8_t flags;
};

extern void destroy_exception_ptr(void **)
    __asm__("_ZNSt13exception_ptrD1Ev");
extern void fulfill_void_promise(struct FutureState **)
    __asm__("_ZNSt3__17promiseIvE9set_valueEv");
extern void destroy_void_promise(struct FutureState **)
    __asm__("_ZNSt3__17promiseIvED1Ev");
extern void destroy_weak_count(struct SharedControl *)
    __asm__("_ZNSt3__119__shared_weak_countD2Ev");

_Static_assert(offsetof(struct FutureState, flags) == 0x28, "future state flags");

static inline __attribute__((always_inline)) void invoke_job_and_fulfill(struct SchedulerJob *job) {
    struct FutureState *state = job->promise;
    if (!state || (state->flags & 1))
        f_7000358150();
    void *exception = state->exception;
    void *empty = NULL;
    destroy_exception_ptr(&empty);
    if (exception)
        f_7000358150();
    struct SchedulerJobBody *work = job->work;
    work->table->invoke(work);
    fulfill_void_promise(&job->promise);
}

void f_70003580dc(const struct QueuedJob *queued) {
    invoke_job_and_fulfill(queued->job);
}

void f_70003585bc(const struct QueuedJob *queued) {
    invoke_job_and_fulfill(queued->job);
}

void f_7000503dcc(const struct QueuedJob *queued) {
    invoke_job_and_fulfill(queued->job);
}

static inline void destroy_scheduler_job(struct SchedulerJob *job) {
    destroy_void_promise(&job->promise);

    struct SchedulerJobBody *storage = (struct SchedulerJobBody *)job->storage;
    struct SchedulerJobBody *work = job->work;
    if (work == storage)
        storage->table->destroy_inline(storage);
    else if (work)
        work->table->destroy_heap(work);
}

void f_7000359138(struct SchedulerJob *job) {
    invoke_job_and_fulfill(job);
    destroy_scheduler_job(job);
    _ZdlPv(job);
}

void f_70003591e0(struct ThreadPayload *payload) {
    payload->body.table = &thread_payload_table;
    destroy_void_function(&payload->function);
}

void f_7000358658(struct SharedControl *control) {
    control->table = &scheduler_job_owner_table;
    destroy_weak_count(control);
}

void f_7000358668(struct SharedControl *control) {
    control->table = &scheduler_job_owner_table;
    destroy_weak_count(control);
    _ZdlPv(control);
}

void f_7000358698(struct SchedulerJobOwner *owner) {
    destroy_scheduler_job(&owner->job);
}
