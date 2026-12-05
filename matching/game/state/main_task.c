#include "../scheduler/callable.h"

struct MainRequestService;

struct MainScheduledCallback {
    struct VoidCallable callable;
    struct MainRequestService *service;
};

extern GAME_LOCAL const struct VoidCallableTable main_scheduled_callback_table;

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
