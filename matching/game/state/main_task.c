#include "../scheduler/scheduler.h"

struct DependencyHandle;
struct DependencyTarget;
struct MainDependency;
struct TweenWeight;

struct DependencyHandleTable {
    unsigned char destructor[8];
    void (*delete_handle)(struct DependencyHandle *);
    unsigned char reserved_10[8];
    void (*acquire_for_update)(struct DependencyHandle *);
    unsigned char reserved_20[0x10];
    void (*acquire_for_selection)(struct DependencyHandle *);
    unsigned char reserved_38[0x30];
    void (*release_target)(struct DependencyHandle *);
};

struct DependencyTargetTable {
    unsigned char reserved[0x100];
    void (*set_weight)(struct DependencyTarget *, float);
};

struct DependencyTarget {
    const struct DependencyTargetTable *table;
    unsigned char reserved_08[0x0c];
    uint32_t flags;
};

struct TweenWeight {
    unsigned char reserved[0x98];
    float current;
};

struct TweenDependency {
    struct DependencyTarget target;
    unsigned char reserved_18[0x138];
    struct TweenWeight *weight;
};

struct DependencyHandle {
    const struct DependencyHandleTable *table;
    struct DependencyTarget *target;
    uint64_t references;
};

struct MainRequestService {
    unsigned char reserved[0x20];
    struct DependencyHandle *primary;
    struct DependencyHandle *alternates[4];
};

struct MainStateView;

struct MainStateViewTable {
    unsigned char reserved[0x28];
    _Bool (*matches_type)(struct MainStateView *, const void *);
};

struct MainStateView {
    const struct MainStateViewTable *table;
    unsigned char reserved[0x278];
    uint8_t force_weight;
    unsigned char reserved_281[8];
    uint8_t allow_weight;
    uint8_t suppress_weight;
};

struct MainStateOwner {
    unsigned char reserved[0x80];
    struct MainStateView *state;
    struct SharedControl *control;
};

struct MainRuntimeContext {
    unsigned char reserved[0x268];
    struct MainStateOwner *state_owner;
    unsigned char reserved_270[0x131];
    uint8_t require_runtime_dependency;
};

struct DependencyWeightSlot {
    unsigned char reserved[8];
    struct DependencyHandle *handle;
    unsigned char reserved_10[0xa8];
    float enabled_weight;
    uint8_t enabled;
};

struct TweenWeightSlot {
    struct DependencyHandle *tween;
    struct DependencyHandle *handle;
    unsigned char reserved_10[0xa8];
    float enabled_weight;
    float target_weight;
    float rate;
    unsigned char reserved_c4[4];
    uint8_t enabled;
    uint8_t tween_active;
    unsigned char reserved_ca[6];
};

struct MainDependency {
    struct DependencyTarget target;
    unsigned char reserved_18[0xc8];
    float blend_duration;
    float blend_elapsed;
    unsigned char reserved_e8[0x28];
    unsigned char update_state[0x20];
    void *update_source;
    unsigned char reserved_138[0x18];
    unsigned char copy_state[0x208];
    uint8_t suppress_update;
    unsigned char reserved_359[0x247];
    struct TweenWeightSlot tween_weight_slots[2];
    struct DependencyWeightSlot weight_slots[2];
};

struct MainScheduledCallback {
    struct VoidCallable callable;
    struct MainRequestService *service;
};

extern GAME_LOCAL const struct VoidCallableTable main_scheduled_callback_table;
extern GAME_LOCAL struct MainRuntimeContext runtime_service_context;
extern GAME_LOCAL uint64_t runtime_service_guard;
extern GAME_LOCAL const unsigned char thread_job_dso_handle[];
extern GAME_LOCAL const void *main_type_token;
extern GAME_LOCAL uint64_t main_type_guard;
extern GAME_LOCAL const unsigned char type_token_table[];
extern GAME_LOCAL void *runtime_dependency;
extern GAME_LOCAL uint8_t suppress_dependency_weight;
extern GAME_LOCAL float frame_delta;

extern int __cxa_guard_acquire(uint64_t *);
extern void __cxa_guard_release(uint64_t *);
extern int f_70000001d0(void (*destructor)(void *), void *, const void *);
extern void f_7000331770(void *);
extern void f_700033a1f0(void *);
extern void f_7000c35fa0(void *, float);
extern void f_7000c36540(void *);
extern void f_7000c37b20(void *, const void *);
extern void f_7000c46c90(struct MainDependency *, _Bool);

_Static_assert(offsetof(struct MainRuntimeContext, require_runtime_dependency) == 0x3a1, "runtime dependency gate");
_Static_assert(offsetof(struct MainDependency, suppress_update) == 0x358, "dependency update gate");
_Static_assert(offsetof(struct MainStateView, suppress_weight) == 0x28a, "Main state weight gate");
_Static_assert(offsetof(struct DependencyWeightSlot, enabled) == 0xbc, "weight slot enable byte");
_Static_assert(offsetof(struct TweenWeightSlot, enabled) == 0xc8, "tween slot enable byte");
_Static_assert(offsetof(struct MainDependency, weight_slots[1]) == 0x800, "last weight slot");

enum {
    DEPENDENCY_UNAVAILABLE = 0x40000000,
    DEPENDENCY_TYPE_MASK = 0x60000007,
    DEPENDENCY_SELECTED_TYPE = 0x20000007,
};

static const uint64_t selection_reference = UINT64_C(0x100);
static const uint64_t update_reference = UINT64_C(0x1000000);
static const uint64_t retained_reference = UINT64_C(0x100000000);

static inline void finish_dependency_release(struct DependencyHandle *handle, uint64_t references) {
    if (!(references & UINT64_C(0xfffff00ff00))) {
        handle->table->release_target(handle);
        if (!(references & UINT64_C(0xffffffff00ff00)))
            handle->table->delete_handle(handle);
    }
}

static inline void drop_dependency_reference(struct DependencyHandle *handle, uint64_t reference) {
    uint64_t previous = __atomic_fetch_sub(&handle->references, reference, __ATOMIC_ACQ_REL);
    finish_dependency_release(handle, previous - reference);
}

static inline void drop_update_reference(struct DependencyHandle *handle) {
    uint64_t previous = __atomic_load_n(&handle->references, __ATOMIC_ACQUIRE);
    uint64_t remaining;
    do {
        remaining = previous - update_reference;
        if ((previous & UINT64_C(0xff000000)) == update_reference)
            remaining &= ~(UINT64_C(1) << 56);
    } while (!__atomic_compare_exchange_n(&handle->references, &previous, remaining, 0,
                                         __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE));
    finish_dependency_release(handle, remaining);
}

static inline _Bool is_selected_dependency(uint32_t flags) {
    return (flags & DEPENDENCY_TYPE_MASK) == DEPENDENCY_SELECTED_TYPE;
}

void f_7000c3a3b0(struct DependencyHandle **result, struct MainRequestService *service) {
    for (size_t i = 4; i != 0; --i) {
        struct DependencyHandle *handle = service->alternates[i - 1];
        if (!handle)
            continue;
        handle->table->acquire_for_selection(handle);
        handle = service->alternates[i - 1];
        _Bool selected = is_selected_dependency(handle->target->flags);
        if (selected) {
            *result = handle;
            __atomic_fetch_add(&handle->references, retained_reference, __ATOMIC_ACQ_REL);
        }
        drop_dependency_reference(handle, selection_reference);
        if (selected)
            return;
    }
    *result = NULL;
}

static inline void set_dependency_weight(struct DependencyHandle **slot, uint8_t *current,
                                         const float *weight, _Bool enabled) {
    if (*current == enabled || !*slot)
        return;
    (*slot)->table->acquire_for_update(*slot);
    struct DependencyHandle *handle = *slot;
    struct DependencyTarget *target = handle->target;
    if (!(target->flags & DEPENDENCY_UNAVAILABLE)) {
        target->table->set_weight(target, enabled ? *weight : 0.0f);
        *current = enabled;
    }
    drop_update_reference(handle);
}

void f_7000c47370(struct DependencyWeightSlot *slot, uint32_t enabled) {
    set_dependency_weight(&slot->handle, &slot->enabled, &slot->enabled_weight, enabled & 1);
}

void f_7000c46f30(struct TweenWeightSlot *slot, uint32_t enabled) {
    set_dependency_weight(&slot->handle, &slot->enabled, &slot->enabled_weight, enabled & 1);
    if (!slot->tween_active || !slot->tween)
        return;

    slot->tween->table->acquire_for_update(slot->tween);
    struct DependencyHandle *handle = slot->tween;
    struct TweenDependency *dependency = (struct TweenDependency *)handle->target;
    if (!(dependency->target.flags & DEPENDENCY_UNAVAILABLE)) {
        float next = __builtin_fmaf(slot->rate, frame_delta, dependency->weight->current);
        float target = slot->target_weight;
        if (slot->rate >= 0.0f ? next >= target : next <= target) {
            slot->tween_active = 0;
            next = target;
            dependency = (struct TweenDependency *)handle->target;
        }
        dependency->weight->current = next;
    }
    drop_update_reference(handle);
}

static inline void ensure_runtime_service(void) {
    uint8_t ready = __atomic_load_n((const uint8_t *)&runtime_service_guard, __ATOMIC_ACQUIRE);
    if (__builtin_expect(!(ready & 1), 0) && __cxa_guard_acquire(&runtime_service_guard)) {
        f_700033a1f0(&runtime_service_context);
        f_70000001d0(f_7000331770, &runtime_service_context, thread_job_dso_handle);
        __cxa_guard_release(&runtime_service_guard);
    }
}

static inline _Bool should_enable_dependency_weight(struct SharedControl **control) {
    ensure_runtime_service();
    struct MainStateOwner *owner = runtime_service_context.state_owner;
    if (!owner)
        return 0;
    struct MainStateView *state = owner->state;
    uint8_t ready = __atomic_load_n((const uint8_t *)&main_type_guard, __ATOMIC_ACQUIRE);
    if (__builtin_expect(!(ready & 1), 0) && __cxa_guard_acquire(&main_type_guard)) {
        main_type_token = type_token_table;
        __cxa_guard_release(&main_type_guard);
    }
    if (!state || !state->table->matches_type(state, &main_type_token))
        return 0;
    *control = owner->control;
    retain_shared(*control);
    return !state->suppress_weight &&
           (state->force_weight || (!suppress_dependency_weight && state->allow_weight));
}

static inline void update_selected_dependency(struct DependencyHandle *primary,
                                              struct MainRequestService *service) {
    struct DependencyHandle *retained;
    f_7000c3a3b0(&retained, service);
    if (!retained)
        return;
    retained->table->acquire_for_selection(retained);
    struct DependencyHandle *selected = retained;
    if (retained->target->flags & DEPENDENCY_UNAVAILABLE) {
        drop_dependency_reference(retained, selection_reference);
        selected = NULL;
    }
    drop_dependency_reference(retained, retained_reference);
    if (!selected)
        return;

    if (is_selected_dependency(selected->target->flags)) {
        struct MainDependency *destination = (struct MainDependency *)primary->target;
        const struct MainDependency *source = (const struct MainDependency *)selected->target;
        f_7000c37b20(destination->copy_state, source->copy_state);
        if (destination->update_source && !destination->suppress_update)
            f_7000c35fa0(destination->update_state, 0.0f);
        else
            f_7000c36540(destination->update_state);
    }

    struct MainDependency *dependency = (struct MainDependency *)primary->target;
    if (dependency->update_source && !dependency->suppress_update)
        f_7000c35fa0(dependency->update_state, frame_delta);

    struct SharedControl *control = NULL;
    _Bool enabled = should_enable_dependency_weight(&control);
    if (dependency->blend_elapsed < dependency->blend_duration) {
        float elapsed = dependency->blend_elapsed + frame_delta;
        _Bool reached_end = elapsed > dependency->blend_duration;
        dependency->blend_elapsed = reached_end ? dependency->blend_duration : elapsed;
        f_7000c46c90(dependency, reached_end);
    }

    f_7000c46f30(&dependency->tween_weight_slots[0], enabled);
    f_7000c46f30(&dependency->tween_weight_slots[1], enabled);
    f_7000c47370(&dependency->weight_slots[0], enabled);
    f_7000c47370(&dependency->weight_slots[1], enabled);
    release_shared(control);
    drop_dependency_reference(selected, selection_reference);
}

void f_7000c39d54(struct MainScheduledCallback *callback) {
    (void)callback;
}

void f_7000c39d58(struct MainScheduledCallback *callback) {
    _ZdlPv(callback);
}

struct MainScheduledCallback *f_7000c39d5c(const struct MainScheduledCallback *source) {
    struct MainScheduledCallback *copy = _Znwm(sizeof(*copy));
    copy->callable.table = &main_scheduled_callback_table;
    copy->service = source->service;
    return copy;
}

void f_7000c39d90(const struct MainScheduledCallback *source, struct MainScheduledCallback *copy) {
    copy->callable.table = &main_scheduled_callback_table;
    copy->service = source->service;
}

void f_7000c39da8(struct MainScheduledCallback *callback) {
    (void)callback;
}

void f_7000c39dac(struct MainScheduledCallback *callback) {
    _ZdlPv(callback);
}

GAME_INDIRECT_CALL void f_7000c39db0(struct SchedulerFuture *result GAME_INDIRECT_RESULT,
                                     const struct MainScheduledCallback *callback) {
    struct MainRequestService *service = callback->service;
    ensure_runtime_service();
    if ((!runtime_service_context.require_runtime_dependency || runtime_dependency) && service->primary) {
        service->primary->table->acquire_for_update(service->primary);
        struct DependencyHandle *primary = service->primary;
        if (is_selected_dependency(primary->target->flags))
            update_selected_dependency(primary, service);
        drop_update_reference(primary);
    }
    result->state = NULL;
}
