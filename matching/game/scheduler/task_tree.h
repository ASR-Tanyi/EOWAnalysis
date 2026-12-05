#pragma once

#include "scheduler.h"

extern void f_7000355eb0(struct TaskGroup *root, struct TaskGroup *inserted);

static inline void destroy_task_node(struct ScheduledTask *task) {
    destroy_scheduler_future(&task->future);
    destroy_void_function(&task->function);
    _ZdlPv(task);
}

static inline void destroy_task_group_node(struct TaskGroup *group) {
    struct TaskHashNode *entry = group->tasks.first;
    while (entry) {
        struct ScheduledTask *task = (struct ScheduledTask *)entry;
        entry = entry->next;
        destroy_task_node(task);
    }
    struct TaskHashNode ***buckets = group->tasks.buckets;
    group->tasks.buckets = NULL;
    if (buckets)
        _ZdlPv(buckets);
    _ZdlPv(group);
}
