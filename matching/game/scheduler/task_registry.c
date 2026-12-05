#include "task_hash.h"
#include "task_tree.h"

static inline struct SchedulerChange *next_change_slot(struct BlockDeque *changes) {
    size_t capacity = changes->begin == changes->end
        ? 0 : (changes->end - changes->begin) * CHANGES_PER_BLOCK - 1;
    if (changes->first + changes->size == capacity)
        f_7000356060(changes);
    size_t index = changes->first + changes->size;
    return deque_entry(changes, index, CHANGES_PER_BLOCK, sizeof(struct SchedulerChange));
}

_Bool f_7000355160(struct Scheduler *scheduler, const int32_t *id,
                   const struct VoidFunction *function, int32_t group) {
    mutex_lock(&scheduler->id_mutex);
    int32_t key = *id;
    if (find_task_id(&scheduler->registered_ids, key)) {
        mutex_unlock(&scheduler->id_mutex);
        return 0;
    }
    f_7000355520(&scheduler->registered_ids, key, key);
    mutex_unlock(&scheduler->id_mutex);

    if (__atomic_load_n(&scheduler->active, __ATOMIC_ACQUIRE) & 1) {
        mutex_lock(&scheduler->change_mutex);
        struct SchedulerChange *pending = next_change_slot(&scheduler->changes);
        key = *id;
        struct VoidFunction copy;
        copy_void_function(&copy, function);
        pending->id = key;
        copy_void_function(&pending->function, &copy);
        pending->group = group;
        pending->kind = INSERT_TASK;
        destroy_void_function(&copy);
        ++scheduler->changes.size;
        mutex_unlock(&scheduler->change_mutex);
    } else {
        struct VoidFunction copy;
        copy_void_function(&copy, function);
        f_7000355830(scheduler, id, &copy, group);
        destroy_void_function(&copy);
    }
    return 1;
}

static inline struct TaskGroup *find_or_insert_group(struct Scheduler *scheduler, int32_t key) {
    struct TaskGroup **link = &scheduler->root;
    struct TaskGroup *parent = (struct TaskGroup *)link;
    while (*link) {
        parent = *link;
        if (key == parent->key)
            return parent;
        link = key < parent->key ? &parent->left : &parent->right;
    }
    struct TaskGroup *group = _Znwm(sizeof(*group));
    *group = (struct TaskGroup){.parent = parent, .key = key, .tasks = {.max_load_factor = 1.0f}};
    *link = group;
    if (scheduler->first->left)
        scheduler->first = scheduler->first->left;
    f_7000355eb0(scheduler->root, group);
    ++scheduler->group_count;
    return group;
}

void f_7000355830(struct Scheduler *scheduler, const int32_t *id,
                  struct VoidFunction *function, int32_t key) {
    mutex_lock(&scheduler->group_mutex);
    struct VoidFunction moved;
    move_void_function(&moved, function);
    struct SchedulerFuture future = {NULL};
    struct TaskGroup *group = find_or_insert_group(scheduler, key);
    int32_t task_id = *id;
    if (!find_task_id(&group->tasks, task_id)) {
        struct ScheduledTask *task = _Znwm(sizeof(*task));
        task->link.id = task_id;
        move_void_function(&task->function, &moved);
        task->link.next = NULL;
        task->link.hash = task_id_hash(task_id);
        task->future = future;
        future.state = NULL;
        size_t count = buckets_for_insert(&group->tasks);
        if (count != group->tasks.bucket_count)
            rehash_task_table(&group->tasks, count);
        link_task_hash_node(&group->tasks, &task->link);
    }
    destroy_scheduler_future(&future);
    destroy_void_function(&moved);
    mutex_unlock(&scheduler->group_mutex);
}

void f_7000359970(struct RemovedTask *removed, struct Scheduler *scheduler, const int32_t *id) {
    mutex_lock(&scheduler->group_mutex);
    struct TaskGroup *end = (struct TaskGroup *)&scheduler->root;
    struct TaskGroup *group = scheduler->first;
    int32_t key = *id;
    for (; group != end; group = next_group(group)) {
        struct TaskHashNode *entry = find_task_id(&group->tasks, key);
        if (!entry)
            continue;
        struct ScheduledTask *task = (struct ScheduledTask *)entry;
        move_void_function(&removed->function, &task->function);
        removed->future = task->future;
        task->future.state = NULL;
        unlink_task_hash_node(&group->tasks, entry);
        destroy_task_node(task);

        if (!group->tasks.size) {
            struct TaskGroup *next = next_group(group);
            if (scheduler->first == group)
                scheduler->first = next;
            --scheduler->group_count;
            f_7000359dc0(scheduler->root, group);
            destroy_task_group_node(group);
        }
        mutex_unlock(&scheduler->group_mutex);
        return;
    }

    /* The original reaches a null task dereference if the ID was never committed. */
    __builtin_trap();
}

void f_7000c3bda0(const int32_t *id) {
    struct Scheduler *scheduler = &frame_scheduler;
    mutex_lock(&scheduler->id_mutex);
    int32_t key = *id;
    if (!find_task_id(&scheduler->registered_ids, key)) {
        mutex_unlock(&scheduler->id_mutex);
        return;
    }
    f_7000c3c050(&scheduler->registered_ids, key);
    mutex_unlock(&scheduler->id_mutex);

    if (__atomic_load_n(&scheduler->active, __ATOMIC_ACQUIRE) & 1) {
        mutex_lock(&scheduler->change_mutex);
        struct SchedulerChange *pending = next_change_slot(&scheduler->changes);
        pending->id = *id;
        pending->function.target = NULL;
        pending->group = 0;
        pending->kind = REMOVE_TASK;
        ++scheduler->changes.size;
        mutex_unlock(&scheduler->change_mutex);
    } else {
        struct RemovedTask removed;
        f_7000359970(&removed, scheduler, id);
        destroy_scheduler_future(&removed.future);
        destroy_void_function(&removed.function);
    }
}
