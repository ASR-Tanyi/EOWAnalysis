#include "task_tree.h"

static inline void rotate_group_left(struct TaskGroup *node) {
    struct TaskGroup *right = node->right;
    node->right = right->left;
    if (node->right)
        node->right->parent = node;
    right->parent = node->parent;
    if (node == node->parent->left)
        node->parent->left = right;
    else
        node->parent->right = right;
    right->left = node;
    node->parent = right;
}

static inline void rotate_group_right(struct TaskGroup *node) {
    struct TaskGroup *left = node->left;
    node->left = left->right;
    if (node->left)
        node->left->parent = node;
    left->parent = node->parent;
    if (node == node->parent->left)
        node->parent->left = left;
    else
        node->parent->right = left;
    left->right = node;
    node->parent = left;
}

void f_7000355eb0(struct TaskGroup *root, struct TaskGroup *node) {
    node->black = node == root;
    while (node != root && !node->parent->black) {
        struct TaskGroup *parent = node->parent;
        struct TaskGroup *grandparent = parent->parent;
        _Bool left_branch = parent == grandparent->left;
        struct TaskGroup *uncle = left_branch ? grandparent->right : grandparent->left;
        if (uncle && !uncle->black) {
            parent->black = 1;
            node = grandparent;
            node->black = node == root;
            uncle->black = 1;
        } else if (left_branch) {
            if (node != parent->left) {
                rotate_group_left(parent);
                parent = node;
            }
            parent->black = 1;
            grandparent->black = 0;
            rotate_group_right(grandparent);
            return;
        } else {
            if (node == parent->left) {
                rotate_group_right(parent);
                parent = node;
            }
            parent->black = 1;
            grandparent->black = 0;
            rotate_group_left(grandparent);
            return;
        }
    }
}

void f_70003320e0(struct TaskGroup *group) {
    if (!group)
        return;
    f_70003320e0(group->left);
    f_70003320e0(group->right);
    destroy_task_group_node(group);
}
