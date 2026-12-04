#include "substate.h"

struct TitleStateMembers {
    const void *table;
    unsigned char unknown_08[8];
    struct SharedControl *weak_owner;
    unsigned char unknown_18[8];
    struct SharedControl *owner;
    const void *observer_table;
    unsigned char unknown_30[8];
    void *observer_begin;
    unsigned char unknown_40[8];
    void *observer_root;
    unsigned char unknown_50[0x10];
    unsigned char mutex[0x10];
    struct SubstateController controller;
    unsigned char unknown_c0[0x10];
    void *resource_ids_begin;
    void *resource_ids_end;
};

extern GAME_LOCAL const unsigned char title_state_vtable[];
extern GAME_LOCAL const unsigned char title_state_base_vtable[];
extern GAME_LOCAL const unsigned char title_state_mutex_vtable[];
extern GAME_LOCAL const unsigned char title_state_owner_vtable[];
extern void f_70016b8530(struct SubstateController *);
extern void f_700036410c(void *root);
extern void destroy_recursive_mutex(void *)
    __asm__("_ZNSt3__115recursive_mutexD1Ev");

_Static_assert(offsetof(struct TitleStateMembers, mutex) == 0x60, "Title mutex");
_Static_assert(offsetof(struct TitleStateMembers, controller) == 0x70, "Title controller");
_Static_assert(offsetof(struct TitleStateMembers, resource_ids_begin) == 0xd0, "queued resources");

void f_70016ba4b0(struct TitleStateMembers *self) {
    self->table = title_state_vtable;
    if (self->resource_ids_begin) {
        self->resource_ids_end = self->resource_ids_begin;
        _ZdlPv(self->resource_ids_begin);
    }
    f_70016b8530(&self->controller);
    self->table = title_state_base_vtable;
    self->observer_table = title_state_mutex_vtable;
    destroy_recursive_mutex(self->mutex);
    f_700036410c(self->observer_root);

    struct SharedControl *owner = self->owner;
    self->observer_table = title_state_owner_vtable;
    self->observer_begin = NULL;
    release_shared(owner);
    if (self->weak_owner)
        release_weak(self->weak_owner);
}
