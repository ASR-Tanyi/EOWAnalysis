#pragma once

#include "callable.h"

struct SchedulerJobBody {
    const struct SchedulerJobTable *table;
};

struct ThreadPayload {
    struct SchedulerJobBody body;
    struct VoidFunction function;
    unsigned char unknown[0x10];
};

struct FutureState;

struct SchedulerJob {
    _Alignas(16) unsigned char storage[0x20];
    struct SchedulerJobBody *work;
    unsigned char padding[8];
    struct FutureState *promise;
};

struct SchedulerJobOwner {
    struct SharedControl control;
    int64_t weak_owners;
    struct SchedulerJob job;
};

struct QueuedJob {
    struct VoidCallable callable;
    struct SchedulerJob *job;
    struct SharedControl *control;
};

struct WaitCompletion {
    struct SchedulerJobBody body;
    uint8_t *finished;
    unsigned char tail[8];
};

extern void construct_void_promise(struct FutureState **)
    __asm__("_ZNSt3__17promiseIvEC1Ev");
extern GAME_LOCAL const struct SchedulerJobTable thread_payload_table;
extern GAME_LOCAL const struct SharedControlTable scheduler_job_owner_table;

static inline void initialize_job_owner(struct SchedulerJobOwner *owner) {
    owner->control = (struct SharedControl){&scheduler_job_owner_table, 0};
    owner->weak_owners = 0;
}

_Static_assert(sizeof(struct ThreadPayload) == 0x50, "thread payload allocation");
_Static_assert(offsetof(struct ThreadPayload, function.target) == 0x30, "thread payload target");
_Static_assert(offsetof(struct SchedulerJob, promise) == 0x30, "scheduler promise");
_Static_assert(offsetof(struct SchedulerJobOwner, job) == 0x20, "shared job storage");
_Static_assert(sizeof(struct SchedulerJobOwner) == 0x60, "shared job allocation");
