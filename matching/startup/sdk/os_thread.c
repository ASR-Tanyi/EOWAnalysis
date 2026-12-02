#include "os.h"

struct ThreadListNode {
    struct ThreadListNode *prev;
    struct ThreadListNode *next;
};

struct TlsManager {
    uint32_t slots_in_use;
    uint32_t reserved;
    uintptr_t destructors[32];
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

extern void construct_thread_manager_impl(void *manager, void *main_thread);
extern void enter_critical_section(void *lock);
extern void leave_critical_section(void *lock);
bool critical_section_owned_by_thread(const uint32_t *lock);
void construct_condition_variable(uint32_t *condition);
extern bool tls_manager_allocate_slot(void *manager, uint32_t *slot, void (*destructor)(void *), bool sdk_slot);
extern uint64_t get_thread_available_core_mask_impl(void *manager);
_Noreturn void exit_thread_manager(void *manager);
_Noreturn void exit_process_with_zero_status(void);
extern _Noreturn void libc_quick_exit(int status);

void construct_critical_section(uint32_t *lock) {
    *lock = 0;
}

void construct_condition_variable(uint32_t *condition) {
    *condition = 0;
}

static inline unsigned char *current_thread(void) {
    return *(unsigned char **)(horizon_tls() + 0x1f8);
}

bool critical_section_owned_by_thread(const uint32_t *lock) {
    uint32_t owner = __atomic_load_n(lock, __ATOMIC_RELAXED) & ~(UINT32_C(1) << 30);
    return owner == *(const uint32_t *)(current_thread() + 0x1b0);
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
    tls->slots_in_use = 0;
    construct_critical_section(&tls->lock);
    __builtin_memset(tls->destructors, 0, sizeof(tls->destructors));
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

uint32_t sdk_allocate_tls_slot(uint32_t *slot, void (*destructor)(void *)) {
    return tls_manager_allocate_slot(sdk_os_manager_slot + 0x2e0, slot, destructor, true) ? 0 : 0x1203;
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
