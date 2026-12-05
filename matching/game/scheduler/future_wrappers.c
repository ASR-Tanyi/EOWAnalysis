#include "scheduler.h"

struct FutureTaskWrapper {
    struct VoidCallable callable;
    struct VoidFunction function;
};

extern GAME_LOCAL const struct VoidCallableTable frame_future_wrapper_table;
extern GAME_LOCAL const struct VoidCallableTable timing_future_wrapper_table;

_Static_assert(sizeof(struct FutureTaskWrapper) == 0x40, "future wrapper allocation");
_Static_assert(offsetof(struct FutureTaskWrapper, function.target) == 0x30, "wrapped callable");

static inline void copy_wrapper(const struct FutureTaskWrapper *source, struct FutureTaskWrapper *copy,
                                const struct VoidCallableTable *table) {
    copy->callable.table = table;
    copy_void_function(&copy->function, &source->function);
}

static inline void invoke_and_return_empty_future(struct SchedulerFuture *result,
                                                  const struct FutureTaskWrapper *wrapper) {
    struct VoidCallable *target = wrapper->function.target;
    if (!target)
        f_7000356aa0();
    target->table->invoke(target);
    result->state = NULL;
}

void f_7000345a6c(int32_t id, int32_t group, const struct VoidFunction *function) {
    struct VoidFunction copy;
    copy_void_function(&copy, function);
    struct FutureTaskWrapper *wrapper = _Znwm(sizeof(*wrapper));
    wrapper->callable.table = &frame_future_wrapper_table;
    move_void_function(&wrapper->function, &copy);

    struct VoidFunction scheduled;
    scheduled.target = &wrapper->callable;
    f_7000355160(&frame_scheduler, &id, &scheduled, group);
    destroy_void_function(&scheduled);
    destroy_void_function(&copy);
}

void f_7000356844(struct FutureTaskWrapper *wrapper) {
    wrapper->callable.table = &frame_future_wrapper_table;
    destroy_void_function(&wrapper->function);
}

void f_7000356884(struct FutureTaskWrapper *wrapper) {
    wrapper->callable.table = &frame_future_wrapper_table;
    destroy_void_function(&wrapper->function);
    _ZdlPv(wrapper);
}

struct FutureTaskWrapper *f_70003568e4(const struct FutureTaskWrapper *source) {
    struct FutureTaskWrapper *copy = _Znwm(sizeof(*copy));
    copy_wrapper(source, copy, &frame_future_wrapper_table);
    return copy;
}

void f_7000356960(const struct FutureTaskWrapper *source, struct FutureTaskWrapper *copy) {
    copy_wrapper(source, copy, &frame_future_wrapper_table);
}

void f_70003569d4(struct FutureTaskWrapper *wrapper) {
    destroy_void_function(&wrapper->function);
}

void f_7000356a08(struct FutureTaskWrapper *wrapper) {
    destroy_void_function(&wrapper->function);
    _ZdlPv(wrapper);
}

GAME_INDIRECT_CALL void f_7000356a5c(struct SchedulerFuture *result GAME_INDIRECT_RESULT,
                                     const struct FutureTaskWrapper *wrapper) {
    invoke_and_return_empty_future(result, wrapper);
}

void f_7000356cb0(struct FutureTaskWrapper *wrapper) {
    wrapper->callable.table = &timing_future_wrapper_table;
    destroy_void_function(&wrapper->function);
}

void f_7000356cf0(struct FutureTaskWrapper *wrapper) {
    wrapper->callable.table = &timing_future_wrapper_table;
    destroy_void_function(&wrapper->function);
    _ZdlPv(wrapper);
}

struct FutureTaskWrapper *f_7000356d50(const struct FutureTaskWrapper *source) {
    struct FutureTaskWrapper *copy = _Znwm(sizeof(*copy));
    copy_wrapper(source, copy, &timing_future_wrapper_table);
    return copy;
}

void f_7000356dcc(const struct FutureTaskWrapper *source, struct FutureTaskWrapper *copy) {
    copy_wrapper(source, copy, &timing_future_wrapper_table);
}

void f_7000356e40(struct FutureTaskWrapper *wrapper) {
    destroy_void_function(&wrapper->function);
}

void f_7000356e74(struct FutureTaskWrapper *wrapper) {
    destroy_void_function(&wrapper->function);
    _ZdlPv(wrapper);
}

GAME_INDIRECT_CALL void f_7000356ec8(struct SchedulerFuture *result GAME_INDIRECT_RESULT,
                                     const struct FutureTaskWrapper *wrapper) {
    invoke_and_return_empty_future(result, wrapper);
}
