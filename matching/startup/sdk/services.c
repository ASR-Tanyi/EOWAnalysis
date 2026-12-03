#include "os.h"

#include <stdatomic.h>

struct OeState {
    uint8_t initialized;
    uint32_t lock;
};

struct AbortObserver;
typedef void (*ObserveAbort)(const void *);

struct AbortObserver {
    ObserveAbort callback;
    struct AbortObserver *next;
    bool registered;
};

struct AbortObserverManager {
    struct AbortObserver *head;
    struct AbortObserver **tail;
    unsigned char lock[];
};

struct CoreSettings {
    _Atomic uint64_t options[5];
    _Atomic uint64_t core_mask;
    _Atomic uint64_t last_option;
};

struct CoreSettingsBanks {
    _Atomic uint32_t version;
    struct CoreSettings banks[2];
};

struct CoreMaskState {
    uint32_t lock;
    uint64_t mask;
};

typedef void (*RuntimeHandler)(void);

struct ApplicationFunctions;
struct ApplicationFunctionsVtable {
    void (*earlier_slots[13])(void);
    void (*report_result)(struct ApplicationFunctions *, uint32_t);
};
struct ApplicationFunctions {
    const struct ApplicationFunctionsVtable *vtable;
};

STARTUP_LOCAL extern struct OeState sdk_oe_state;
STARTUP_LOCAL extern uint8_t sdk_fs_startup_flag, sdk_fs_access_log, sdk_fs_application_result;
STARTUP_LOCAL extern uint32_t sdk_fs_initialized;
STARTUP_LOCAL extern struct AbortObserver sdk_application_abort_observer;
STARTUP_LOCAL extern struct CoreSettingsBanks sdk_core_settings_banks;
STARTUP_LOCAL extern struct CoreMaskState sdk_core_mask_state;
STARTUP_LOCAL extern const char sdk_empty_diagnostic_string[];
STARTUP_LOCAL extern RuntimeHandler sdk_startup_runtime_handler;
STARTUP_LOCAL extern RuntimeHandler sdk_runtime_handler_one_slot, sdk_runtime_handler_two_slot;
STARTUP_LOCAL extern void runtime_handler_zero(void);
STARTUP_LOCAL extern void unavailable_runtime_handler(void);

extern void log_manager_initialize(void);
extern void apm_initialize(void);
extern void initialize_applet(void);
extern void initialize_aoc_hipc(void);
extern void initialize_parental_controls_session(void);
extern uint64_t get_thread_available_core_mask(void);
void observe_application_abort(const void *info);
extern struct ApplicationFunctions *get_application_functions(void);
extern struct AbortObserverManager *get_sdk_abort_observer_manager(void);
extern uint32_t initialize_time_domain(bool use_network_time);
void select_startup_runtime_handler(uint32_t selection);
extern _Noreturn void abort_with_metadata(const char *, const char *, const char *, uint32_t);
extern _Noreturn void abort_with_result_metadata(const char *, const char *, const char *, uint32_t,
                                                  const uint32_t *, const char *);

void initialize_sdk_abort_observer_holder(struct AbortObserver *observer, ObserveAbort callback);
void register_sdk_abort_observer(struct AbortObserver *observer);
uint32_t initialize_time_api(void);

void nndiagStartup(void) {
    log_manager_initialize();
}

void initialize_oe(void) {
    sdk_mutex_lock(&sdk_oe_state.lock);
    if (!(sdk_oe_state.initialized & 1)) {
        sdk_oe_state.initialized = 1;
        apm_initialize();
        initialize_applet();
    }
    sdk_mutex_unlock(&sdk_oe_state.lock);
}

void initialize_add_on_content(void) {
    initialize_aoc_hipc();
}

void initialize_fs_for_application(void) {
    if (sdk_fs_startup_flag == 1 || sdk_fs_initialized != 0)
        abort_without_message();
    sdk_fs_initialized = 1;
}

void set_local_application_access_log(bool enabled) {
    sdk_fs_access_log = enabled;
}

void set_result_handled_by_application(bool enabled) {
    sdk_fs_application_result = enabled;
}

void initialize_parental_controls(void) {
    initialize_parental_controls_session();
}

void initialize_application_abort_observer(void) {
    struct AbortObserver *observer = &sdk_application_abort_observer;
    initialize_sdk_abort_observer_holder(observer, observe_application_abort);
    register_sdk_abort_observer(observer);
}

void observe_application_abort(const void *info) {
    uint32_t result = *(const uint32_t *)((const unsigned char *)info + 0x30);
    struct ApplicationFunctions *application = get_application_functions();
    application->vtable->report_result(application, result ? result & 0x3fffff : 0x2a2);
}

void initialize_sdk_abort_observer_holder(struct AbortObserver *observer, ObserveAbort callback) {
    observer->callback = callback;
    observer->next = NULL;
    observer->registered = false;
}

void register_sdk_abort_observer(struct AbortObserver *observer) {
    struct AbortObserverManager *manager = get_sdk_abort_observer_manager();
    acquire_write_lock(manager->lock);
    *manager->tail = observer;
    manager->tail = &observer->next;
    observer->next = NULL;
    observer->registered = true;
    release_write_lock(manager->lock);
}

void nntimeStartup(void) {
    uint32_t result = initialize_time_api();
    if (result)
        abort_with_result(&result);
    select_startup_runtime_handler(1);
}

uint32_t initialize_time_api(void) {
    return initialize_time_domain(true);
}

void select_startup_runtime_handler(uint32_t selection) {
    RuntimeHandler handler;
    switch (selection) {
    case 0: handler = runtime_handler_zero; break;
    case 1: handler = sdk_runtime_handler_one_slot; break;
    case 2: handler = sdk_runtime_handler_two_slot; break;
    default: abort_without_message();
    }
    if (handler == unavailable_runtime_handler)
        abort_without_message();
    sdk_startup_runtime_handler = handler;
}

void publish_startup_core_mask(uint64_t mask) {
    if (mask & ~get_thread_available_core_mask())
        abort_without_message();

    sdk_core_mask_state.mask = mask;
    sdk_mutex_lock(&sdk_core_mask_state.lock);
    uint64_t options[5];
    uint64_t last_option;
    uint32_t version;
    do {
        version = atomic_load_explicit(&sdk_core_settings_banks.version, memory_order_relaxed);
        struct CoreSettings *source = &sdk_core_settings_banks.banks[version & 1];
        for (size_t i = 0; i < 5; ++i)
            options[i] = atomic_load_explicit(&source->options[i], memory_order_relaxed);
        last_option = atomic_load_explicit(&source->last_option, memory_order_relaxed);
        atomic_thread_fence(memory_order_acquire);
    } while (version != atomic_load_explicit(&sdk_core_settings_banks.version, memory_order_relaxed));

    uint32_t next = atomic_load_explicit(&sdk_core_settings_banks.version, memory_order_relaxed) + 1;
    struct CoreSettings *dest = &sdk_core_settings_banks.banks[next & 1];
    for (size_t i = 0; i < 5; ++i)
        atomic_store_explicit(&dest->options[i], options[i], memory_order_relaxed);
    atomic_store_explicit(&dest->core_mask, mask, memory_order_relaxed);
    atomic_store_explicit(&dest->last_option, last_option, memory_order_relaxed);
    atomic_store_explicit(&sdk_core_settings_banks.version, next, memory_order_release);
    sdk_mutex_unlock(&sdk_core_mask_state.lock);
}

_Noreturn void abort_without_message(void) {
    const char *empty = sdk_empty_diagnostic_string;
    abort_with_metadata(empty, empty, empty, 0);
}

_Noreturn void abort_with_result(const uint32_t *result) {
    const char *empty = sdk_empty_diagnostic_string;
    abort_with_result_metadata(empty, empty, empty, 0, result, empty);
}

extern _Noreturn void unexpected_default_with_location(const char *function, const char *file, int line);

_Noreturn void unexpected_default(void) {
    const char *empty = sdk_empty_diagnostic_string;
    unexpected_default_with_location(empty, empty, 0);
}
