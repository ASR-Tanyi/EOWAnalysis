#include "callable.h"

void f_700035b60c(struct VoidFunction *left, struct VoidFunction *right) {
    if (right == left)
        return;
    struct VoidCallable *left_value = left->target;
    struct VoidCallable *right_value = right->target;
    struct VoidCallable *left_inline = inline_callable(left);
    struct VoidCallable *right_inline = inline_callable(right);

    if (left_value == left_inline) {
        if (right_value == right_inline) {
            _Alignas(16) unsigned char storage[0x20];
            struct VoidCallable *temporary = (struct VoidCallable *)storage;
            left_inline->table->clone_inline(left_inline, temporary);
            left->target->table->destroy_inline(left->target);
            left->target = NULL;
            right->target->table->clone_inline(right->target, left_inline);
            right->target->table->destroy_inline(right->target);
            right->target = NULL;
            left->target = left_inline;
            temporary->table->clone_inline(temporary, right_inline);
            temporary->table->destroy_inline(temporary);
        } else {
            left_inline->table->clone_inline(left_inline, right_inline);
            left->target->table->destroy_inline(left->target);
            left->target = right->target;
        }
        right->target = right_inline;
    } else if (right_value == right_inline) {
        right_inline->table->clone_inline(right_inline, left_inline);
        right->target->table->destroy_inline(right->target);
        right->target = left->target;
        left->target = left_inline;
    } else {
        left->target = right_value;
        right->target = left_value;
    }
}
