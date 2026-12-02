#include "../include/rtld.h"

void run_module_init_callbacks(void) {
    struct RtldModule *const head = &rtld_auto_modules;
    struct RtldModule *first = head->next;
    if (first == head)
        return;
    struct RtldModule *cursor = head;
    do {
        struct RtldModule *previous = cursor->prev;
        if (previous->init) {
            previous->init();
            previous = cursor->prev;
            first = head->next;
        }
        cursor = previous;
    } while (cursor != first);
}

void run_module_fini_callbacks(void) {
    struct RtldModule *const head = &rtld_auto_modules;
    for (struct RtldModule *module = head->next; module != head; module = module->next) {
        if (module->fini)
            module->fini();
    }
}

void set_loader_ready_flag(void) {
    rtld_loader_ready = 1;
}

StartupCallback get_early_sdk_callback(void) {
    return set_loader_ready_flag;
}

StartupCallback get_module_init_callback(void) {
    return run_module_init_callbacks;
}

StartupCallback get_module_fini_callback(void) {
    return run_module_fini_callbacks;
}
