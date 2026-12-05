#pragma once

#include "queue.h"

/* Clang puts the C++ indirect result in x8 with these attributes on AArch64. */
#define GAME_INDIRECT_CALL __attribute__((swiftcall))
#define GAME_INDIRECT_RESULT __attribute__((swift_indirect_result))

struct SchedulerFuture {
    struct FutureState *state;
};

struct ScheduledTask {
    struct ScheduledTask *next;
    unsigned char unknown[0x18];
    struct VoidFunction function;
    struct SchedulerFuture future;
};

struct TaskTable {
    void *buckets;
    size_t bucket_count;
    struct ScheduledTask *first;
    size_t size;
};

struct TaskGroup {
    struct TaskGroup *left;
    struct TaskGroup *right;
    struct TaskGroup *parent;
    unsigned char unknown[0x10];
    struct TaskTable tasks;
};

enum SchedulerChangeKind {
    INSERT_TASK,
    REMOVE_TASK,
    CLEAR_TASKS,
    CHANGE_TASK_GROUP,
    NO_CHANGE
};

struct SchedulerChange {
    int32_t id;
    struct VoidFunction function;
    uint32_t group;
    uint32_t kind;
};

struct SchedulerChangeDeque {
    struct SchedulerChange **allocation;
    struct SchedulerChange **begin;
    struct SchedulerChange **end;
    struct SchedulerChange **limit;
    size_t first;
    size_t size;
};

struct Scheduler {
    struct TaskGroup *first;
    struct TaskGroup *root;
    size_t group_count;
    uint64_t group_mutex;
    unsigned char unknown[0x30];
    struct SchedulerChangeDeque changes;
    uint64_t change_mutex;
    uint8_t active;
};

struct SchedulerChangeCallback {
    struct VoidCallable callable;
    struct Scheduler *scheduler;
};

struct TaskWaitCallback {
    struct SchedulerJobBody body;
    struct TaskTable *tasks;
    struct ThreadJobQueue *waiting_thread;
    uint8_t *finished;
};

extern void destroy_scheduler_future(struct SchedulerFuture *)
    __asm__("_ZNSt3__16futureIvED1Ev");
extern GAME_LOCAL const struct VoidCallableTable scheduler_change_table;
extern GAME_LOCAL const struct SchedulerJobTable task_wait_table;

_Static_assert(offsetof(struct ScheduledTask, function.target) == 0x40, "task callback");
_Static_assert(offsetof(struct ScheduledTask, future) == 0x50, "task result");
_Static_assert(offsetof(struct TaskGroup, tasks.first) == 0x38, "group's first task");
_Static_assert(sizeof(struct SchedulerChange) == 0x50, "scheduled change stride");
_Static_assert(offsetof(struct SchedulerChange, kind) == 0x44, "scheduled change kind");
_Static_assert(offsetof(struct Scheduler, changes.size) == 0x78, "pending change count");
_Static_assert(offsetof(struct Scheduler, active) == 0x88, "scheduler active flag");
_Static_assert(sizeof(struct TaskWaitCallback) == 0x20, "packaged wait callback storage");
