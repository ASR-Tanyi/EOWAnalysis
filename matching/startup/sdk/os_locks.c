#include "os.h"

extern void initialize_critical_section(uint32_t *lock);
extern bool try_enter_critical_section(uint32_t *lock);

void initialize_critical_section(uint32_t *lock) {
    *lock = 0;
}

void initialize_sdk_mutex(uint32_t *lock) {
    initialize_critical_section(lock);
}

bool sdk_mutex_is_owned(const uint32_t *lock) {
    return critical_section_owned_by_thread(lock);
}

bool sdk_mutex_trylock(uint32_t *lock) {
    if (critical_section_owned_by_thread(lock))
        abort_without_message();
    return try_enter_critical_section(lock);
}

bool try_enter_critical_section(uint32_t *lock) {
    uint32_t owner = thread_handle(current_thread());
    uint32_t empty = 0;
    return __atomic_compare_exchange_n(lock, &empty, owner, false, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE);
}

static inline uint32_t load_lock_exclusive(const uint32_t *lock) {
    uint32_t value;
    __asm__ volatile("ldaxr %w0, %1" : "=r"(value) : "Q"(*lock) : "memory");
    return value;
}

static inline bool store_lock_exclusive(uint32_t *lock, uint32_t value) {
    uint32_t failed;
    __asm__ volatile("stlxr %w0, %w2, %1" : "=&r"(failed), "+Q"(*lock) : "r"(value) : "memory");
    return !failed;
}

void enter_critical_section(void *storage) {
    uint32_t *lock = storage;
    uint32_t self = thread_handle(current_thread());
    uint32_t owner = load_lock_exclusive(lock);

    for (;;) {
        if (!owner) {
            if (store_lock_exclusive(lock, self))
                return;
        } else if ((owner & ThreadHandleWaiters) || store_lock_exclusive(lock, owner | ThreadHandleWaiters)) {
            uint32_t result = svc_arbitrate_lock(owner & ~(uint32_t)ThreadHandleWaiters, lock, self);
            if (result)
                abort_with_result(&result);
            owner = load_lock_exclusive(lock);
            if ((owner & ~(uint32_t)ThreadHandleWaiters) == self) {
                __asm__ volatile("clrex" : : : "memory");
                return;
            }
            continue;
        }
        owner = load_lock_exclusive(lock);
    }
}

void leave_critical_section(void *storage) {
    uint32_t *lock = storage;
    uint32_t self = thread_handle(current_thread());
    if (__atomic_compare_exchange_n(lock, &self, 0, false, __ATOMIC_RELEASE, __ATOMIC_RELAXED))
        return;

    uint32_t result = svc_arbitrate_unlock(lock);
    if (result)
        abort_with_result(&result);
}

struct Mutex {
    uint8_t initialized;
    uint8_t recursive;
    int level;
    uint32_t depth;
    unsigned char *owner;
    uint32_t lock;
};

_Static_assert(offsetof(struct Mutex, lock) == 0x18, "SDK mutex lock");

void initialize_mutex(void *storage, bool recursive, int level) {
    struct Mutex *mutex = storage;
    construct_critical_section(&mutex->lock);
    mutex->recursive = recursive;
    mutex->level = level;
    mutex->depth = 0;
    mutex->owner = NULL;
    mutex->initialized = 1;
}

void lock_mutex(void *storage) {
    struct Mutex *mutex = storage;
    unsigned char *thread = current_thread();
    if (!mutex->recursive || mutex->owner != thread)
        enter_critical_section(&mutex->lock);
    mutex->owner = thread;
    ++mutex->depth;
}

void unlock_mutex(void *storage) {
    struct Mutex *mutex = storage;
    if (--mutex->depth == 0) {
        mutex->owner = NULL;
        leave_critical_section(&mutex->lock);
    }
}

void sdk_recursive_mutex_lock(struct SdkRecursiveMutex *mutex) {
    if (!critical_section_owned_by_thread(&mutex->lock))
        enter_critical_section(&mutex->lock);
    if (++mutex->depth == 0)
        abort_without_message();
}

void sdk_recursive_mutex_unlock(struct SdkRecursiveMutex *mutex) {
    if (!critical_section_owned_by_thread(&mutex->lock))
        abort_without_message();
    if (--mutex->depth == 0)
        leave_critical_section(&mutex->lock);
}

void signal_condition_variable(uint32_t *condition) {
    if (__atomic_load_n(condition, __ATOMIC_RELAXED))
        svc_signal_process_wide_key(condition, 1);
}

void broadcast_condition_variable(uint32_t *condition) {
    if (__atomic_load_n(condition, __ATOMIC_RELAXED))
        svc_signal_process_wide_key(condition, -1);
}

void wait_condition_variable(uint32_t *condition, uint32_t *lock) {
    uint32_t owner = __atomic_load_n(lock, __ATOMIC_RELAXED) & ~(uint32_t)ThreadHandleWaiters;
    if (owner != thread_handle(get_current_thread()))
        abort_without_message();
    uint32_t result = svc_wait_process_wide_key(lock, condition, thread_handle(get_current_thread()), -1);
    if (result)
        abort_with_result(&result);
}

struct ReaderWriterLock {
    union {
        uint64_t state;
        struct {
            uint32_t owner_handle;
            uint32_t counts;
        };
    };
    uint32_t reserved08;
    uint32_t writer_read_depth;
    unsigned char reserved10[8];
    unsigned char *writer;
    uint32_t writer_depth;
    uint32_t readers_condition;
    uint32_t writers_condition;
};

_Static_assert(offsetof(struct ReaderWriterLock, writer) == 0x18, "writer pointer");
_Static_assert(offsetof(struct ReaderWriterLock, writers_condition) == 0x28, "writer condition key");

#define ACTIVE_READERS (UINT64_C(0x3ff) << 32)
#define WAITING_READERS (UINT64_C(0x3ff) << 42)
#define WAITING_WRITERS (UINT64_C(0x3ff) << 52)
#define WRITER_ACTIVE (UINT64_C(1) << 62)
#define WRITER_WAITER (INT64_C(1) << 52)
#define OWNER_HANDLE_MASK UINT64_C(0xffffffff)

extern void acquire_write_lock_impl(struct ReaderWriterLock *lock);
extern void release_write_lock_impl(struct ReaderWriterLock *lock);
extern void acquire_read_lock_impl(struct ReaderWriterLock *lock);
extern void release_read_lock_impl(struct ReaderWriterLock *lock);

void acquire_read_lock(void *lock) {
    acquire_read_lock_impl(lock);
}

void release_read_lock(void *lock) {
    release_read_lock_impl(lock);
}

void acquire_write_lock(void *lock) {
    acquire_write_lock_impl(lock);
}

void release_write_lock(void *storage) {
    struct ReaderWriterLock *lock = storage;
    if (lock->writer != current_thread())
        abort_without_message();
    release_write_lock_impl(lock);
}

static uint64_t adjust_writer_waiters(uint64_t state, int64_t change) {
    return (state & ~WAITING_WRITERS) | ((state & WAITING_WRITERS) + change);
}

void acquire_write_lock_impl(struct ReaderWriterLock *lock) {
    unsigned char *thread = current_thread();
    if (lock->writer == thread) {
        ++lock->writer_depth;
        return;
    }

    uint32_t self = thread_handle(thread);
    uint64_t state = __atomic_load_n(&lock->state, __ATOMIC_RELAXED);
    bool queued = false;
    for (;;) {
        uint32_t owner = (uint32_t)state;
        if (!owner && !(state & ACTIVE_READERS)) {
            uint64_t next = queued ? adjust_writer_waiters(state, -WRITER_WAITER) : state;
            next |= WRITER_ACTIVE | self;
            if (__atomic_compare_exchange_n(&lock->state, &state, next, false,
                                            __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE))
                break;
            continue;
        }

        uint64_t next = queued ? state : adjust_writer_waiters(state, WRITER_WAITER);
        uint32_t new_owner = owner ? owner | ThreadHandleWaiters : self;
        next = (next & ~OWNER_HANDLE_MASK) | new_owner;
        if (!__atomic_compare_exchange_n(&lock->state, &state, next, false,
                                         __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE))
            continue;

        if (owner) {
            uint32_t result = svc_arbitrate_lock(owner & ~(uint32_t)ThreadHandleWaiters, &lock->owner_handle, self);
            if (result)
                abort_with_result(&result);
            state = __atomic_load_n(&lock->state, __ATOMIC_RELAXED);
            queued = true;
            if (((uint32_t)state & ~(uint32_t)ThreadHandleWaiters) != self)
                continue;
        } else {
            state = next;
        }

        for (;;) {
            if (state & ACTIVE_READERS) {
                wait_condition_variable(&lock->writers_condition, &lock->owner_handle);
                state = __atomic_load_n(&lock->state, __ATOMIC_RELAXED);
                continue;
            }
            uint64_t active = adjust_writer_waiters(state, -WRITER_WAITER) | WRITER_ACTIVE;
            if (__atomic_compare_exchange_n(&lock->state, &state, active, false,
                                            __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE))
                break;
        }
        break;
    }
    lock->writer = thread;
    ++lock->writer_depth;
}

void release_write_lock_impl(struct ReaderWriterLock *lock) {
    --lock->writer_depth;
    uint64_t state = __atomic_load_n(&lock->state, __ATOMIC_RELAXED);
    if (lock->writer_read_depth || lock->writer_depth)
        return;

    lock->writer = NULL;
    if (state & WAITING_WRITERS)
        signal_condition_variable(&lock->writers_condition);
    else if (state & WAITING_READERS)
        broadcast_condition_variable(&lock->readers_condition);

    bool waiting;
    uint64_t next;
    do {
        waiting = (state & ThreadHandleWaiters) != 0;
        next = state & ~WRITER_ACTIVE;
        if (!waiting)
            next &= ~OWNER_HANDLE_MASK;
    } while (!__atomic_compare_exchange_n(&lock->state, &state, next, false,
                                          __ATOMIC_RELEASE, __ATOMIC_RELAXED));

    if (waiting) {
        uint32_t result = svc_arbitrate_unlock(&lock->owner_handle);
        if (result)
            abort_with_result(&result);
    }
}
