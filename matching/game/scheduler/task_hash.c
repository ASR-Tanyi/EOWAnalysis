#include "task_hash.h"

__attribute__((noinline)) void f_7000356640(struct TaskTable *table, size_t count) {
    rehash_task_table(table, count);
}

void f_7000355520(struct TaskTable *table, int32_t key, int32_t id) {
    if (find_task_id(table, key))
        return;
    struct TaskHashNode *node = _Znwm(sizeof(*node));
    node->id = id;
    node->hash = task_id_hash(key);
    size_t count = buckets_for_insert(table);
    if (count != table->bucket_count)
        f_7000356640(table, count);
    link_task_hash_node(table, node);
}

void f_7000c3c050(struct TaskTable *table, int32_t id) {
    struct TaskHashNode *node = find_task_id(table, id);
    if (!node)
        return;
    unlink_task_hash_node(table, node);
    _ZdlPv(node);
}
