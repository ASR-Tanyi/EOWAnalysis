#include "registry.h"
#include "../scheduler/callable.h"

struct RegistryHash {
    struct RegistryNode ***buckets;
    size_t bucket_count;
    struct RegistryNode *first;
    size_t size;
};

struct DetachedNode {
    struct RegistryNode *node;
    struct RegistryNode **owner;
    uint8_t owns_node;
};

void f_700274aa90(struct DetachedNode *out, struct RegistryHash *table,
                  struct RegistryNode *node) {
    size_t count = table->bucket_count;
    int power_of_two = __builtin_popcountll(count) < 2;
    size_t bucket = bucket_for(node->hash, count, power_of_two);

    /* Each bucket points to the link preceding its first node. */
    struct RegistryNode **previous = table->buckets[bucket];
    while (*previous != node)
        previous = &(*previous)->next;

    if (previous == &table->first ||
        bucket_for(((const struct RegistryNode *)previous)->hash, count, power_of_two) != bucket) {
        if (!node->next || bucket_for(node->next->hash, count, power_of_two) != bucket)
            table->buckets[bucket] = NULL;
    }
    if (node->next) {
        size_t next_bucket = bucket_for(node->next->hash, count, power_of_two);
        if (next_bucket != bucket)
            table->buckets[next_bucket] = previous;
    }

    *previous = node->next;
    node->next = NULL;
    --table->size;
    out->node = node;
    out->owner = &table->first;
    out->owns_node = 1;
}

struct TrackedObject;

struct RegistryRecord {
    void *registration;
    struct SharedControl *registration_owner;
    unsigned char metadata[0x10];
    struct TrackedObject *object;
    struct SharedControl *object_owner;
};

struct RegistryTreeNode {
    struct RegistryTreeNode *left;
    struct RegistryTreeNode *right;
    struct RegistryTreeNode *parent;
    unsigned char unknown[0x10];
    struct RegistryRecord record;
};

struct RegistryTree {
    struct RegistryTreeNode *first;
    struct RegistryTreeNode *root;
    size_t count;
};

extern void f_7000359dc0(struct RegistryTreeNode *root, struct RegistryTreeNode *node);

_Static_assert(offsetof(struct RegistryTreeNode, record.registration_owner) == 0x30, "registration owner");
_Static_assert(offsetof(struct RegistryTreeNode, record.object_owner) == 0x50, "object owner");

static inline struct RegistryTreeNode *successor(struct RegistryTreeNode *node) {
    if (node->right) {
        node = node->right;
        while (node->left)
            node = node->left;
        return node;
    }
    while (node->parent->left != node)
        node = node->parent;
    return node->parent;
}

struct RegistryTreeNode *f_700274abf0(struct RegistryTree *tree, struct RegistryTreeNode *node) {
    struct RegistryTreeNode *next = successor(node);
    if (tree->first == node)
        tree->first = next;
    --tree->count;
    f_7000359dc0(tree->root, node);
    release_shared(node->record.object_owner);
    release_shared(node->record.registration_owner);
    _ZdlPv(node);
    return next;
}

struct TrackedObjectTable {
    unsigned char unknown[0x20];
    void (*update)(struct TrackedObject *);
};

struct TrackedObject {
    const struct TrackedObjectTable *table;
};

struct StatusReceiver {
    const struct StatusReceiverTable *table;
};

struct StatusReceiverTable {
    unsigned char unknown[0x18];
    unsigned (*get_status)(struct StatusReceiver *);
};

struct RemovalCallback {
    const struct RemovalCallbackTable *table;
};

struct RemovalCallbackTable {
    unsigned char unknown[0x30];
    void (*invoke)(struct RemovalCallback *, struct RegistryRecord *);
};

struct RuntimeRegistry {
    struct RegistryTree tree;
    unsigned char deferred_changes[0x30];
    struct RegistryHash hash;
    unsigned char unknown_68[8];
    uint64_t mutex;
    int32_t iteration_depth;
    unsigned char unknown_7c[0x44];
    struct RemovalCallback removal;
};

struct RegistryIterationCallback {
    struct VoidCallable callable;
    struct RuntimeRegistry *registry;
};

extern GAME_LOCAL const struct VoidCallableTable registry_iteration_table;
extern void recursive_mutex_lock(void *) __asm__("_ZNSt3__115recursive_mutex4lockEv");
extern void recursive_mutex_unlock(void *) __asm__("_ZNSt3__115recursive_mutex6unlockEv");

_Static_assert(offsetof(struct RuntimeRegistry, hash) == 0x48, "object hash");
_Static_assert(offsetof(struct RuntimeRegistry, iteration_depth) == 0x78, "iteration depth");
_Static_assert(offsetof(struct RuntimeRegistry, removal) == 0xc0, "removal callback");

static inline _Bool is_complete(struct TrackedObject *object) {
    /* The vtable prefix supplies the displacement to the virtual status base. */
    const ptrdiff_t *base_offset = (const ptrdiff_t *)((uintptr_t)object->table - 0x30);
    struct StatusReceiver *status = (struct StatusReceiver *)((unsigned char *)object + *base_offset);
    return status->table->get_status(status) & 1;
}

void f_700274ad00(struct RuntimeRegistry *registry) {
    recursive_mutex_lock(&registry->mutex);
    ++registry->iteration_depth;
    recursive_mutex_unlock(&registry->mutex);

    struct RegistryIterationCallback post_iteration = {{&registry_iteration_table}, registry};
    struct RegistryTreeNode *end = (struct RegistryTreeNode *)&registry->tree.root;
    struct RegistryTreeNode *node = registry->tree.first;
    while (node != end) {
        struct TrackedObject *object = node->record.object;
        struct SharedControl *owner = node->record.object_owner;
        retain_shared(owner);
        _Bool complete = is_complete(object);
        if (!complete) {
            object->table->update(object);
            complete = is_complete(object);
        }

        if (complete) {
            struct RegistryRecord removed = node->record;
            retain_shared(removed.registration_owner);
            retain_shared(removed.object_owner);
            node = f_700274abf0(&registry->tree, node);
            struct RegistryNode *entry = f_7002749f50(
                (struct RegistryNode *const *)registry->hash.buckets, registry->hash.bucket_count,
                (uintptr_t)object);
            if (entry) {
                struct DetachedNode detached;
                f_700274aa90(&detached, &registry->hash, entry);
                if (detached.node)
                    _ZdlPv(detached.node);
            }
            registry->removal.table->invoke(&registry->removal, &removed);
            release_shared(removed.object_owner);
            release_shared(removed.registration_owner);
        } else {
            node = successor(node);
        }
        release_shared(owner);
    }

    post_iteration.callable.table->invoke(&post_iteration.callable);
    post_iteration.callable.table->destroy_inline(&post_iteration.callable);
}

void f_700274affc(struct RegistryIterationCallback *callback) {
    _ZdlPv(callback);
}

struct RegistryIterationCallback *f_700274b000(const struct RegistryIterationCallback *source) {
    struct RegistryIterationCallback *copy = _Znwm(sizeof(*copy));
    copy->callable.table = &registry_iteration_table;
    copy->registry = source->registry;
    return copy;
}

void f_700274b034(const struct RegistryIterationCallback *source, struct RegistryIterationCallback *copy) {
    copy->callable.table = &registry_iteration_table;
    copy->registry = source->registry;
}

void f_700274b04c(struct RegistryIterationCallback *callback) {
    (void)callback;
}

void f_700274b050(struct RegistryIterationCallback *callback) {
    _ZdlPv(callback);
}
