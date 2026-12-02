#include "../include/startup.h"

void thunk_to_init_libc0_110e30(void);
void thunk_to_init_libc1_110e40(void);
void thunk_to_init_libc2_110e50(void);
void nninitInitializeSdkModule(void);
void nninitFinalizeSdkModule(void);
_Noreturn void nnosQuickExit(void);

extern void nnosInitialize(uintptr_t thread_handle, uintptr_t argument_block);
extern void nninitStartup(void);
extern void nnMain(void);

_Noreturn void sdk_start(uintptr_t thread_handle, uintptr_t argument_block,
                         StartupCallback early, StartupCallback init, StartupCallback fini) {
    thunk_to_init_libc0_110e30();
    nnosInitialize(thread_handle, argument_block);
    early();
    thunk_to_init_libc1_110e40();
    nninitInitializeSdkModule();
    nninitStartup();
    thunk_to_init_libc2_110e50();
    init();
    nnMain();
    fini();
    nninitFinalizeSdkModule();
    nnosQuickExit();
}

__attribute__((noinline)) void _init_libc0(void) {}
__attribute__((noinline)) void _init_libc2(void) {}
extern void run_libc_init_hooks(void);
extern void initialize_libc_random_state(const void *seed);

__attribute__((noinline)) void _init_libc1(void) {
    run_libc_init_hooks();
    initialize_libc_random_state(NULL);
}

void thunk_to_init_libc0_110e30(void) { _init_libc0(); }
void thunk_to_init_libc1_110e40(void) { _init_libc1(); }
void thunk_to_init_libc2_110e50(void) { _init_libc2(); }

extern void nndiagStartup(void);
void uses_nn_os_GetThreadAvailableCoreMask_14b5f0(void);
extern void initialize_virtual_address_memory(void);
extern void initialize_oe(void);
extern void initialize_add_on_content(void);
extern void initialize_error_context_writer(void);
extern void initialize_fs_for_application(void);
extern void set_local_application_access_log(bool enabled);
extern void initialize_parental_controls(void);
extern void set_result_handled_by_application(bool enabled);
extern void initialize_application_abort_observer(void);
extern void nntimeStartup(void);
extern _Noreturn void quick_exit_os(void);

void nninitInitializeSdkModule(void) {
    nndiagStartup();
    uses_nn_os_GetThreadAvailableCoreMask_14b5f0();
    initialize_virtual_address_memory();
    initialize_oe();
    initialize_add_on_content();
    initialize_error_context_writer();
    initialize_fs_for_application();
    set_local_application_access_log(true);
    initialize_parental_controls();
    set_result_handled_by_application(true);
    initialize_application_abort_observer();
    nntimeStartup();
}

void nninitFinalizeSdkModule(void) {}

_Noreturn void nnosQuickExit(void) {
    quick_exit_os();
}

extern uint64_t get_thread_available_core_mask(void);
extern void publish_startup_core_mask(uint64_t mask);

void uses_nn_os_GetThreadAvailableCoreMask_14b5f0(void) {
    publish_startup_core_mask(get_thread_available_core_mask());
}
