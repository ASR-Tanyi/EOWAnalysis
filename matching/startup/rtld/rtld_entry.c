#include "../include/rtld.h"

STARTUP_LOCAL extern const unsigned char rtld_image_start[], rtld_image_end[];
STARTUP_LOCAL extern unsigned char rtld_bss_start[], rtld_bss_end[];
STARTUP_LOCAL extern const struct RtldDyn rtld_dynamic[];

extern void sdk_start(uintptr_t thread_handle, uintptr_t argument_block,
                      StartupCallback early, StartupCallback init, StartupCallback fini);

/* The entry adapter routes nonzero x0 to the exception path and falls into this
 * body for a normal process start. Only the low 32 bits of x1 reach the SDK.
 */
_Noreturn void rtld_entry(uintptr_t exception, uint32_t thread_handle) {
    (void)exception;
    fill_bytes(rtld_bss_start, 0, (uintptr_t)rtld_bss_end - (uintptr_t)rtld_bss_start);
    apply_loader_self_relocations((uintptr_t)rtld_image_start, rtld_dynamic);
    initialize_module_loader((uintptr_t)rtld_image_start, rtld_dynamic);

    StartupCallback early = get_early_sdk_callback();
    StartupCallback init = get_module_init_callback();
    StartupCallback fini = get_module_fini_callback();
    sdk_start(thread_handle, (uintptr_t)rtld_image_end, early, init, fini);
    for (;;) {}
}
