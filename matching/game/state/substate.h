#pragma once

#include "../abi.h"

struct Callback {
    const struct CallbackTable *table;
};

struct CallbackTable {
    unsigned char unknown[0x30];
    void (*invoke)(struct Callback *, uint32_t *);
};

struct TransitionCallback {
    const struct TransitionCallbackTable *table;
};

struct NameView {
    const char *data;
    size_t length;
};

struct TransitionCallbackTable {
    unsigned char unknown[0x30];
    void (*invoke)(struct TransitionCallback *, uint8_t *, const struct NameView *);
};

struct TickCallback {
    const struct TickCallbackTable *table;
};

struct TickCallbackTable {
    unsigned char unknown[0x30];
    void (*invoke)(struct TickCallback *);
};

struct Substate {
    unsigned char entry_storage[0x20];
    struct Callback *enter;
    unsigned char tick_storage[0x28];
    struct TickCallback *tick;
    unsigned char exit_storage[0x28];
    struct Callback *leave;
    unsigned char padding[8];
    struct NameView name;
};

struct SubstateController {
    const struct SubstateControllerTable *table;
    uint8_t active;
    uint8_t previous;
    uint8_t pending;
    unsigned char unknown_0b;
    float elapsed;
    unsigned char unknown_10[0x20];
    struct TransitionCallback *on_enter;
    unsigned char unknown_38[8];
    const struct Substate *begin;
    const struct Substate *end;
};

struct SubstateControllerTable {
    unsigned char unknown[0x20];
    void (*enter)(struct SubstateController *, uint8_t);
    void (*tick)(struct SubstateController *);
    void (*leave)(struct SubstateController *, uint8_t);
};

_Static_assert(sizeof(struct Substate) == 0xa0, "substate record");
_Static_assert(offsetof(struct Substate, enter) == 0x20, "entry callable");
_Static_assert(offsetof(struct Substate, tick) == 0x50, "tick callable");
_Static_assert(offsetof(struct Substate, leave) == 0x80, "exit callable");
_Static_assert(offsetof(struct Substate, name) == 0x90, "substate name");
_Static_assert(offsetof(struct SubstateController, elapsed) == 0x0c, "elapsed time");
_Static_assert(offsetof(struct SubstateController, begin) == 0x40, "record list");

extern _Noreturn void f_70016b88a8(void);
