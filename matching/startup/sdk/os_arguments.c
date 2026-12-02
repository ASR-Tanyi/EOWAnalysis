#include "os.h"

typedef void (*ExceptionHandler)(void *);

STARTUP_LOCAL extern int sdk_host_argc;
STARTUP_LOCAL extern char **sdk_host_argv;
STARTUP_LOCAL extern ExceptionHandler *sdk_exception_handler_slot;
STARTUP_LOCAL extern uintptr_t *sdk_exception_stack_start_slot;
STARTUP_LOCAL extern uintptr_t *sdk_exception_stack_end_slot;
STARTUP_LOCAL extern void **sdk_exception_info_slot;

void set_host_argc(int count) {
    sdk_host_argc = count;
}

void set_host_argv(char **values) {
    sdk_host_argv = values;
}

void set_user_exception_handler(ExceptionHandler callback, void *stack, size_t size, void *info) {
    *sdk_exception_handler_slot = callback;
    *sdk_exception_stack_start_slot = callback ? (uintptr_t)stack : 0;
    *sdk_exception_stack_end_slot = callback ? (uintptr_t)stack + size : 0;
    *sdk_exception_info_slot = callback ? info : NULL;
}
