#include "../abi.h"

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

struct VoidCallable {
    const struct VoidCallableTable *table;
};

struct VoidCallableTable {
    unsigned char unknown[0x30];
    void (*invoke)(struct VoidCallable *);
};

struct ThreadPayload {
    unsigned char storage[0x30];
    struct VoidCallable *callable;
};

void f_7000359358(const struct ThreadPayload *payload) {
    struct VoidCallable *callable = payload->callable;
    if (!callable)
        f_7000356aa0();
    callable->table->invoke(callable);
}

struct WaitCompletion {
    const void *table;
    uint8_t *finished;
};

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

struct SchedulerJobBody {
    const struct SchedulerJobTable *table;
};

struct SchedulerJobTable {
    unsigned char unknown[0x28];
    void (*invoke)(struct SchedulerJobBody *);
};

struct FutureState {
    unsigned char unknown[0x10];
    void *exception;
    unsigned char unknown_18[0x10];
    uint8_t flags;
};

struct SchedulerJob {
    unsigned char storage[0x20];
    struct SchedulerJobBody *work;
    unsigned char padding[8];
    struct FutureState *promise;
};

struct QueuedJob {
    const void *table;
    struct SchedulerJob *job;
};

extern void destroy_exception_ptr(void **)
    __asm__("_ZNSt13exception_ptrD1Ev");
extern void fulfill_void_promise(struct FutureState **)
    __asm__("_ZNSt3__17promiseIvE9set_valueEv");

_Static_assert(offsetof(struct FutureState, flags) == 0x28, "future state flags");
_Static_assert(offsetof(struct SchedulerJob, promise) == 0x30, "scheduler promise");

void f_70003580dc(const struct QueuedJob *queued) {
    struct SchedulerJob *job = queued->job;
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
