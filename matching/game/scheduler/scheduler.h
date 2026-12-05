#pragma once

#include "queue.h"

/* Clang puts the C++ indirect result in x8 with these attributes on AArch64. */
#define GAME_INDIRECT_CALL __attribute__((swiftcall))
#define GAME_INDIRECT_RESULT __attribute__((swift_indirect_result))

struct SchedulerFuture {
    struct FutureState *state;
};

struct TaskHashNode {
    struct TaskHashNode *next;
    uint64_t hash;
    int32_t id;
};

struct ScheduledTask {
    struct TaskHashNode link;
    struct VoidFunction function;
    struct SchedulerFuture future;
};

struct TaskTable {
    struct TaskHashNode ***buckets;
    size_t bucket_count;
    struct TaskHashNode *first;
    size_t size;
    float max_load_factor;
};

struct TaskGroup {
    struct TaskGroup *left;
    struct TaskGroup *right;
    struct TaskGroup *parent;
    uint8_t black;
    unsigned char padding[7];
    int32_t key;
    struct TaskTable tasks;
};

enum SchedulerChangeKind {
    INSERT_TASK,
    REMOVE_TASK,
    CLEAR_TASKS,
    CHANGE_TASK_GROUP,
    NO_CHANGE
};

enum { CHANGES_PER_BLOCK = 51 };

struct SchedulerChange {
    int32_t id;
    struct VoidFunction function;
    int32_t group;
    uint32_t kind;
};

struct Scheduler {
    struct TaskGroup *first;
    struct TaskGroup *root;
    size_t group_count;
    uint64_t group_mutex;
    struct TaskTable registered_ids;
    uint64_t id_mutex;
    struct BlockDeque changes;
    uint64_t change_mutex;
    uint8_t active;
};

struct RemovedTask {
    struct VoidFunction function;
    struct SchedulerFuture future;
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
extern _Bool f_7000355160(struct Scheduler *, const int32_t *, const struct VoidFunction *, int32_t);
extern void f_7000355830(struct Scheduler *, const int32_t *, struct VoidFunction *, int32_t);
extern void f_7000359970(struct RemovedTask *, struct Scheduler *, const int32_t *);
extern void f_70003320e0(struct TaskGroup *root);
extern void f_7000356060(struct BlockDeque *changes);
extern GAME_LOCAL struct Scheduler frame_scheduler;
extern GAME_LOCAL const struct VoidCallableTable scheduler_change_table;
extern GAME_LOCAL const struct SchedulerJobTable task_wait_table;

_Static_assert(sizeof(struct TaskHashNode) == 0x18, "ID node allocation");
_Static_assert(sizeof(struct ScheduledTask) == 0x60, "task node allocation");
_Static_assert(offsetof(struct ScheduledTask, function.target) == 0x40, "task callback");
_Static_assert(offsetof(struct ScheduledTask, future) == 0x50, "task result");
_Static_assert(sizeof(struct TaskGroup) == 0x50, "task group allocation");
_Static_assert(offsetof(struct TaskGroup, key) == 0x20, "task group key");
_Static_assert(offsetof(struct TaskGroup, tasks.first) == 0x38, "group's first task");
_Static_assert(sizeof(struct SchedulerChange) == 0x50, "scheduled change stride");
_Static_assert(offsetof(struct SchedulerChange, kind) == 0x44, "scheduled change kind");
_Static_assert(offsetof(struct Scheduler, registered_ids) == 0x20, "registered ID table");
_Static_assert(offsetof(struct Scheduler, id_mutex) == 0x48, "registered ID mutex");
_Static_assert(offsetof(struct Scheduler, changes.size) == 0x78, "pending change count");
_Static_assert(offsetof(struct Scheduler, active) == 0x88, "scheduler active flag");
_Static_assert(sizeof(struct TaskWaitCallback) == 0x20, "packaged wait callback storage");
_Static_assert(offsetof(struct RemovedTask, future) == 0x30, "removed task future");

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
