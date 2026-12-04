#include "registry.h"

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

struct RegistryTreeNode {
    struct RegistryTreeNode *left;
    struct RegistryTreeNode *right;
    struct RegistryTreeNode *parent;
    unsigned char unknown[0x18];
    struct SharedControl *registration;
    unsigned char unknown_38[0x18];
    struct SharedControl *object;
};

struct RegistryTree {
    struct RegistryTreeNode *first;
    struct RegistryTreeNode *root;
    size_t count;
};

extern void f_7000359dc0(struct RegistryTreeNode *root, struct RegistryTreeNode *node);

_Static_assert(offsetof(struct RegistryTreeNode, registration) == 0x30, "registration owner");
_Static_assert(offsetof(struct RegistryTreeNode, object) == 0x50, "object owner");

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
    release_shared(node->object);
    release_shared(node->registration);
    _ZdlPv(node);
    return next;
}
