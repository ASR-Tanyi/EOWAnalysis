#include "substate.h"

struct GameState {
    unsigned char unknown[0x68];
    uint8_t status;
};

struct TitleState {
    struct GameState state;
    unsigned char padding[7];
    struct SubstateController controller;
};

_Static_assert(offsetof(struct TitleState, controller) == 0x70, "Title controller");

extern void f_7001671e80(struct GameState *);
extern void f_70016b7c10(struct GameState *);
extern void f_70016ba4b0(struct TitleState *);
extern void f_70016b9490(struct TitleState *, uint32_t resource_id);
extern GAME_LOCAL float frame_delta;

void f_700165acf0(struct GameState *self) {
    f_7001671e80(self);
}

void f_700165acf4(struct GameState *self) {
    f_7001671e80(self);
    _ZdlPv(self);
}

void *f_700165ad18(struct GameState *self) {
    return (unsigned char *)self + 0x30;
}

uint8_t f_700165ad20(const struct GameState *self) {
    return self->status;
}

int f_700165b5d8(void) {
    return 0;
}

void f_700169c42c(struct GameState *self) {
    f_70016b7c10(self);
}

void f_700169c430(struct GameState *self) {
    f_70016b7c10(self);
    _ZdlPv(self);
}

void f_70016b88bc(struct TitleState *self) {
    f_70016ba4b0(self);
}

void f_70016b88c0(struct TitleState *self) {
    f_70016ba4b0(self);
    _ZdlPv(self);
}

void f_70016b88e4(struct TitleState *self) {
    struct SubstateController *controller = &self->controller;
    controller->table->tick(controller);
}

enum { NO_SUBSTATE = 0xfe };

static inline void change_substate(struct SubstateController *self, uint8_t next) {
    self->table->leave(self, next);
    uint8_t previous = self->active;
    self->active = next;
    self->previous = previous;
    self->table->enter(self, previous);
    self->pending = NO_SUBSTATE;
}

void f_70016b8778(struct SubstateController *self) {
    uint8_t pending = self->pending;
    if (pending != NO_SUBSTATE)
        change_substate(self, pending);

    size_t active = self->active;
    if (active != NO_SUBSTATE) {
        const struct Substate *records = self->begin;
        if (active >= (size_t)(self->end - records))
            f_70016b88a8();
        struct TickCallback *tick = records[active].tick;
        if (tick)
            tick->table->invoke(tick);
    }
    self->elapsed += frame_delta;
}

void f_70016b9420(struct TitleState *self) {
    f_70016b9490(self, 0x4f);
    f_70016b9490(self, 0x50);
    change_substate(&self->controller, 1);
}
