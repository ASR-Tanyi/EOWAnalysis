#include "os.h"

#include <string.h>

struct ThreadListNode {
    struct ThreadListNode *prev;
    struct ThreadListNode *next;
};

struct ThreadObject {
    struct ThreadListNode link;
    struct ThreadListNode secondary_list;
    unsigned char reserved20[0x20];
    uint8_t state;
    uint8_t reserved41;
    uint16_t reserved42;
    int16_t priority;
    uint16_t initial_flags;
    void *stack_base;
    void *original_stack;
    size_t stack_size;
    void *argument;
    void (*entry)(void *);
    uint64_t reserved70;
    uint64_t reserved78;
    uintptr_t tls_values[32];
    char name[0x20];
    const char *display_name;
    uint32_t critical_section;
    uint32_t condition;
    uint32_t handle;
    uint32_t reserved1b4;
    uint64_t id;
};

_Static_assert(offsetof(struct ThreadObject, tls_values) == 0x80, "thread TLS values");
_Static_assert(offsetof(struct ThreadObject, critical_section) == 0x1a8, "thread lock");
_Static_assert(offsetof(struct ThreadObject, handle) == 0x1b0, "thread handle");
_Static_assert(sizeof(struct ThreadObject) == 0x1c0, "thread object size");

struct TlsManager {
    int32_t application_slots_in_use;
    uint32_t reserved;
    void (*destructors[32])(uintptr_t);
    uint32_t lock;
};

typedef void *(*TlsAllocate)(size_t, size_t);
typedef void (*TlsFree)(void *, size_t);

struct TlsAllocator {
    TlsAllocate allocate;
    TlsFree release;
};

STARTUP_LOCAL extern const char sdk_main_thread_name[11];
STARTUP_LOCAL extern struct TlsAllocator sdk_tls_allocator;
STARTUP_LOCAL extern uintptr_t *sdk_boot_parameter_slot;

extern void construct_thread_manager_impl(void *manager, void *main_thread);
extern void setup_thread_object(struct ThreadObject *thread, void (*entry)(void *), void *argument,
                                void *stack, size_t size, int priority);
bool critical_section_owned_by_thread(const uint32_t *lock);
extern bool tls_manager_allocate_slot(struct TlsManager *manager, uint32_t *slot, void (*destructor)(uintptr_t),
                                      bool sdk_slot);
extern int search_unused_tls_slot(const struct TlsManager *manager, bool sdk_slot);
extern void clear_thread_tls_slots(void *manager, int slot);
STARTUP_LOCAL void tls_slot_noop_destructor(uintptr_t value);
extern uint64_t get_thread_available_core_mask_impl(void *manager);
_Noreturn void exit_thread_manager(void *manager);
_Noreturn void exit_process_with_zero_status(void);
_Noreturn void exit_process_from_thread_manager(void *manager);
_Noreturn void exit_process_or_abort(void);
extern _Noreturn void libc_quick_exit(int status);

void construct_critical_section(uint32_t *lock) {
    *lock = 0;
}

void construct_condition_variable(uint32_t *condition) {
    *condition = 0;
}

unsigned char *get_current_thread(void) {
    return current_thread();
}

bool critical_section_owned_by_thread(const uint32_t *lock) {
    uint32_t owner = __atomic_load_n(lock, __ATOMIC_RELAXED) & ~(uint32_t)ThreadHandleWaiters;
    return owner == thread_handle(current_thread());
}

void setup_thread_object(struct ThreadObject *thread, void (*entry)(void *), void *argument,
                         void *stack, size_t size, int priority) {
    memset(thread, 0, sizeof(*thread));
    thread->initial_flags = 1;
    construct_critical_section(&thread->critical_section);
    construct_condition_variable(&thread->condition);
    thread->link = (struct ThreadListNode){&thread->link, &thread->link};
    thread->secondary_list = (struct ThreadListNode){&thread->secondary_list, &thread->secondary_list};
    thread->state = 1;
    thread->reserved41 = 0;
    thread->reserved42 = 0;
    thread->priority = (int16_t)priority;
    thread->reserved1b4 = 0;
    thread->name[0] = '\0';
    thread->display_name = thread->name;
    thread->stack_base = stack;
    thread->original_stack = stack;
    thread->stack_size = size;
    thread->argument = argument;
    thread->entry = entry;
    thread->reserved70 = 0;
    thread->reserved78 = 0;
    __builtin_memset(thread->tls_values, 0, sizeof(thread->tls_values));
}

void construct_thread_manager_impl(void *manager, void *main_thread) {
    (void)manager;
    struct ThreadObject *thread = main_thread;
    struct HorizonMemoryInfo stack;
    uint32_t page_info = 0;
    union {
        uint32_t setup_result;
        uint64_t thread_id;
    } scratch;
    scratch.setup_result = svc_query_memory(&stack, &page_info, (uintptr_t)__builtin_frame_address(0));
    if (scratch.setup_result)
        abort_with_result(&scratch.setup_result);

    int32_t priority = 0;
    const uintptr_t *boot_parameter = sdk_boot_parameter_slot;
    uint32_t handle = (uint32_t)*boot_parameter;
    scratch.setup_result = svc_get_thread_priority(&priority, handle);
    if (scratch.setup_result)
        abort_with_result(&scratch.setup_result);
    setup_thread_object(thread, NULL, NULL, (void *)stack.address, stack.size, priority - 28);
    thread->handle = (uint32_t)*boot_parameter;

    scratch.thread_id = 0;
    uint32_t result = svc_get_thread_id(&scratch.thread_id, handle);
    if (result)
        abort_with_result(&result);
    thread->id = scratch.thread_id;
    uintptr_t tls = *(uintptr_t *)(horizon_tls() + 0x1f0);
    __asm__ volatile("msr tpidr_el0, %0" : : "r"(tls) : "memory");
}

void construct_thread_manager(void *manager) {
    unsigned char *bytes = manager;
    struct ThreadListNode *thread = (void *)(bytes + 8);
    construct_thread_manager_impl(manager, thread);
    uint32_t *lock = (void *)(bytes + 0x1c8);
    construct_critical_section(lock);

    struct ThreadListNode *head = (void *)(bytes + 0x1d0);
    uint64_t *stack_bytes = (void *)(bytes + 0x1e0);
    uint32_t *thread_count = (void *)(bytes + 0x1e8);
    *thread_count = 0;
    head->next = head;
    *stack_bytes = 0;
    head->prev = head;
    bytes[0x48] = 3;
    *(struct ThreadListNode **)(horizon_tls() + 0x1f8) = thread;

    char *name = (char *)(bytes + 0x188);
    __builtin_memcpy(name + 7, "ead", 4);
    *(char **)(bytes + 0x1a8) = name;
    __builtin_memcpy(name, sdk_main_thread_name, 8);

    enter_critical_section(lock);
    struct ThreadListNode *prev = thread->prev;
    thread->prev = head->prev;
    prev->next = head;
    head->prev->next = thread;
    head->prev = prev;
    ++*thread_count;
    *stack_bytes += *(const size_t *)(bytes + 0x60);
    leave_critical_section(lock);
}

void construct_tls_manager(void *storage) {
    struct TlsManager *tls = storage;
    tls->application_slots_in_use = 0;
    construct_critical_section(&tls->lock);
    __builtin_memset(tls->destructors, 0, sizeof(tls->destructors));
}

int search_unused_tls_slot(const struct TlsManager *manager, bool sdk_slot) {
    if (sdk_slot) {
        for (int slot = 31; slot >= 17; --slot)
            if (!manager->destructors[slot])
                return slot;
    } else {
        for (int slot = 0; slot < 16; ++slot)
            if (!manager->destructors[slot])
                return slot;
    }
    abort_without_message();
}

void tls_slot_noop_destructor(uintptr_t value) {
    (void)value;
}

void clear_thread_tls_slots(void *manager, int slot) {
    unsigned char *bytes = manager;
    uint32_t *lock = (void *)(bytes + 0x1c8);
    struct ThreadListNode *head = (void *)(bytes + 0x1d0);
    enter_critical_section(lock);
    for (struct ThreadListNode *node = head->next; node != head; node = node->next) {
        struct ThreadObject *thread = (void *)node;
        thread->tls_values[slot] = 0;
    }
    leave_critical_section(lock);
}

bool tls_manager_allocate_slot(struct TlsManager *manager, uint32_t *slot, void (*destructor)(uintptr_t),
                               bool sdk_slot) {
    uint32_t *thread_lock = (void *)(current_thread() + 0x1a8);
    enter_critical_section(thread_lock);
    enter_critical_section(&manager->lock);
    bool allocated = sdk_slot || manager->application_slots_in_use < 16;
    int index = 0;
    if (allocated) {
        index = search_unused_tls_slot(manager, sdk_slot);
        manager->destructors[index] = destructor ? destructor : tls_slot_noop_destructor;
        if (!sdk_slot)
            ++manager->application_slots_in_use;
    }
    leave_critical_section(&manager->lock);
    leave_critical_section(thread_lock);
    if (allocated) {
        clear_thread_tls_slots(sdk_os_manager_slot + 0xf0, index);
        *slot = (uint32_t)index;
    }
    return allocated;
}

void sdk_mutex_lock(void *lock) {
    if (critical_section_owned_by_thread(lock))
        abort_without_message();
    enter_critical_section(lock);
}

void sdk_mutex_unlock(void *lock) {
    if (!critical_section_owned_by_thread(lock))
        abort_without_message();
    leave_critical_section(lock);
}

void initialize_reader_writer_lock(void *storage) {
    unsigned char *bytes = storage;
    construct_critical_section(storage);
    construct_condition_variable((void *)(bytes + 0x24));
    construct_condition_variable((void *)(bytes + 0x28));

    uint32_t *flags = (void *)(bytes + 4);
    uint32_t highest_flag = *flags & (UINT32_C(1) << 31);
    *(uint32_t *)(bytes + 0x20) = 0;
    *(uint32_t *)(bytes + 0xc) = 0;
    *(uint64_t *)(bytes + 0x18) = 0;
    *flags = highest_flag;
    bytes[0x10] = 1;
}

void set_thread_local_memory_allocator(TlsAllocate allocate, TlsFree release) {
    if (!allocate || sdk_tls_allocator.allocate || !release || sdk_tls_allocator.release)
        abort_without_message();
    sdk_tls_allocator = (struct TlsAllocator){allocate, release};
}

uint32_t sdk_allocate_tls_slot(uint32_t *slot, void (*destructor)(uintptr_t)) {
    void *manager = sdk_os_manager_slot + 0x2e0;
    return tls_manager_allocate_slot(manager, slot, destructor, true) ? 0 : 0x1203;
}

uint32_t allocate_application_tls_slot(uint32_t *slot, void (*destructor)(uintptr_t)) {
    void *manager = sdk_os_manager_slot + 0x2e0;
    return tls_manager_allocate_slot(manager, slot, destructor, false) ? 0 : 0x1203;
}

static inline uintptr_t *tls_values(void) {
    return (uintptr_t *)(current_thread() + 0x80);
}

uintptr_t get_tls_value(uint32_t slot) {
    return tls_values()[slot];
}

void set_tls_value(uint32_t slot, uintptr_t value) {
    tls_values()[slot] = value;
}

uint64_t get_thread_available_core_mask(void) {
    return get_thread_available_core_mask_impl(sdk_os_manager_slot + 0xf0);
}

uint64_t get_thread_available_core_mask_impl(void *manager) {
    (void)manager;
    return query_info_or_abort(HorizonInfo_CoreMask, HORIZON_CURRENT_PROCESS, 0);
}

_Noreturn void quick_exit_os(void) {
    exit_thread_manager(sdk_os_manager_slot + 0xf0);
}

_Noreturn void exit_thread_manager(void *manager) {
    (void)manager;
    exit_process_with_zero_status();
}

_Noreturn void exit_process_with_zero_status(void) {
    libc_quick_exit(0);
}

_Noreturn void nnos_exit_process(void) {
    exit_process_from_thread_manager(sdk_os_manager_slot + 0xf0);
}

_Noreturn void exit_process_from_thread_manager(void *manager) {
    (void)manager;
    exit_process_or_abort();
}

_Noreturn void exit_process_or_abort(void) {
    svc_exit_process();
    abort_without_message();
}
