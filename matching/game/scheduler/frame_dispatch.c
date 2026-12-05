#include "scheduler.h"

typedef GAME_INDIRECT_CALL void (*InvokeTask)(struct SchedulerFuture *result GAME_INDIRECT_RESULT,
                                             struct VoidCallable *callable);

struct TaskInvocationTable {
    unsigned char lifetime_slots[0x30];
    InvokeTask invoke;
};

struct SchedulerWorker;

typedef GAME_INDIRECT_CALL void (*CreateWorker)(struct SchedulerWorker *result GAME_INDIRECT_RESULT,
                                                uint32_t index, struct VoidFunction *function);

struct WorkerFactory {
    struct VoidCallable callable;
    CreateWorker create;
};

struct SchedulerWorkerGroup {
    struct SchedulerWorker *begin;
    struct SchedulerWorker *end;
    struct SchedulerWorker *limit;
    struct CallableDeque jobs;
    uint64_t mutex;
    uint64_t condition;
};

struct QueueLock {
    uint64_t *mutex;
    _Bool owns_lock;
};

extern GAME_INDIRECT_CALL void get_promise_future(struct SchedulerFuture *result GAME_INDIRECT_RESULT,
                                                  struct FutureState **promise)
    __asm__("_ZNSt3__17promiseIvE10get_futureEv");
extern unsigned hardware_concurrency(void) __asm__("_ZNSt3__16thread20hardware_concurrencyEv");
extern void notify_one(void *) __asm__("_ZNSt3__118condition_variable10notify_oneEv");
extern void wait_for_notification(void *, struct QueueLock *)
    __asm__("_ZNSt3__118condition_variable4waitERNS_11unique_lockINS_5mutexEEE");
extern int __cxa_guard_acquire(uint64_t *guard);
extern void __cxa_guard_release(uint64_t *guard);
extern int f_70000001d0(void (*destructor)(void *), void *object, const void *dso);
extern void f_7000331350(struct SchedulerWorkerGroup *group);
extern GAME_INDIRECT_CALL void f_7000357560(struct SchedulerWorker *result GAME_INDIRECT_RESULT,
                                           uint32_t index, struct VoidFunction *function);
extern void f_70003575d0(struct SchedulerWorkerGroup *, size_t, struct VoidFunction *);

extern GAME_LOCAL struct SchedulerWorkerGroup scheduler_workers;
extern GAME_LOCAL uint64_t scheduler_workers_guard;
extern GAME_LOCAL unsigned char scheduler_workers_owner[];
extern GAME_LOCAL const struct VoidCallableTable scheduler_worker_factory_table;
extern GAME_LOCAL const struct VoidCallableTable queued_task_wait_table;

_Static_assert(offsetof(struct SchedulerWorkerGroup, jobs) == 0x18, "worker queue");
_Static_assert(offsetof(struct SchedulerWorkerGroup, condition) == 0x50, "worker notification");

void f_700033133c(void *owner) {
    f_7000331350((struct SchedulerWorkerGroup *)((unsigned char *)owner + 8));
}

GAME_INDIRECT_CALL void f_7000358e00(struct SchedulerWorker *result GAME_INDIRECT_RESULT,
                                     const struct WorkerFactory *factory, const uint32_t *index,
                                     struct VoidFunction *function) {
    CreateWorker create = factory->create;
    uint32_t worker = *index;
    struct VoidFunction captured;
    move_void_function(&captured, function);
    create(result, worker, &captured);
    destroy_void_function(&captured);
}

static inline struct TaskGroup *next_group(struct TaskGroup *group) {
    if (group->right) {
        group = group->right;
        while (group->left)
            group = group->left;
        return group;
    }
    while (group->parent->left != group)
        group = group->parent;
    return group->parent;
}

static inline void ensure_scheduler_workers(void) {
    uint8_t *initialized = (uint8_t *)&scheduler_workers_guard;
    if ((__atomic_load_n(initialized, __ATOMIC_ACQUIRE) & 1) ||
        !__cxa_guard_acquire(&scheduler_workers_guard))
        return;

    unsigned workers = hardware_concurrency() - 1;
    struct VoidFunction function;
    struct WorkerFactory *factory = (struct WorkerFactory *)function.storage;
    *factory = (struct WorkerFactory){{&scheduler_worker_factory_table}, f_7000357560};
    function.target = &factory->callable;
    f_70003575d0(&scheduler_workers, workers, &function);
    destroy_void_function(&function);
    f_70000001d0(f_700033133c, scheduler_workers_owner, thread_job_dso_handle);
    __cxa_guard_release(&scheduler_workers_guard);
}

static inline void wait_for_task_group(struct TaskTable *tasks) {
    struct ThreadJobQueue *queue = current_thread_job_queue();
    uint8_t finished = 0;
    ensure_scheduler_workers();

    struct SchedulerJobOwner *owner = _Znwm(sizeof(*owner));
    initialize_job_owner(owner);
    struct TaskWaitCallback *wait = (struct TaskWaitCallback *)owner->job.storage;
    *wait = (struct TaskWaitCallback){{&task_wait_table}, tasks, queue, &finished};
    owner->job.work = &wait->body;
    construct_void_promise(&owner->job.promise);
    struct SchedulerFuture future;
    get_promise_future(&future, &owner->job.promise);

    mutex_lock(&scheduler_workers.mutex);
    retain_shared(&owner->control);
    append_queued_job(&scheduler_workers.jobs, owner, &queued_task_wait_table);
    mutex_unlock(&scheduler_workers.mutex);
    notify_one(&scheduler_workers.condition);
    release_shared(&owner->control);
    destroy_scheduler_future(&future);

    while (!(__atomic_load_n(&finished, __ATOMIC_ACQUIRE) & 1)) {
        struct QueueLock lock = {&queue->mutex, 1};
        mutex_lock(lock.mutex);
        while (!queue->jobs.size)
            wait_for_notification(&queue->condition, &lock);
        if (lock.owns_lock)
            mutex_unlock(lock.mutex);
        while (f_700274ba80(queue)) {
        }
    }
}

void f_7000357070(struct Scheduler *scheduler) {
    __atomic_store_n(&scheduler->active, 1, __ATOMIC_RELEASE);
    struct VoidFunction after;
    struct SchedulerChangeCallback *callback = (struct SchedulerChangeCallback *)after.storage;
    *callback = (struct SchedulerChangeCallback){{&scheduler_change_table}, scheduler};
    after.target = &callback->callable;

    mutex_lock(&scheduler->group_mutex);
    struct TaskGroup *end = (struct TaskGroup *)&scheduler->root;
    for (struct TaskGroup *group = scheduler->first; group != end; group = next_group(group)) {
        uint32_t pending = 0;
        for (struct ScheduledTask *task = group->tasks.first; task; task = task->next) {
            struct VoidCallable *target = task->function.target;
            if (!target)
                f_7000356aa0();
            const struct TaskInvocationTable *table = (const struct TaskInvocationTable *)target->table;
            struct SchedulerFuture result;
            table->invoke(&result, target);
            struct SchedulerFuture previous = task->future;
            task->future = result;
            result.state = NULL;
            destroy_scheduler_future(&previous);
            destroy_scheduler_future(&result);
            pending += task->future.state != NULL;
        }
        if (pending)
            wait_for_task_group(&group->tasks);
    }
    mutex_unlock(&scheduler->group_mutex);

    if (!after.target)
        f_7000356aa0();
    after.target->table->invoke(after.target);
    destroy_void_function(&after);
}
