#include "os.h"
#include "os_pthread.h"

#include <errno.h>

enum PthreadMutexType { PthreadMutex_Normal, PthreadMutex_Recursive, PthreadMutex_ErrorCheck };
enum PthreadOnceState { PthreadOnce_New, PthreadOnce_Running, PthreadOnce_Complete };

struct PthreadValue {
    void *value;
    uint64_t generation;
};

struct PthreadValueTable {
    uint64_t reserved[2];
    struct PthreadValue entries[128];
};

struct PthreadKey {
    uint64_t generation;
    void (*destructor)(void *);
};

struct PthreadKeyTable {
    uint64_t reserved[2];
    struct PthreadKey entries[128];
};

STARTUP_LOCAL extern struct SdkRecursiveMutex sdk_pthread_once_mutex;
STARTUP_LOCAL extern const struct PthreadValueTable sdk_pthread_empty_values;
STARTUP_LOCAL extern const struct PthreadKeyTable sdk_pthread_keys;

extern void initialize_sdk_mutex(uint32_t *lock);
extern bool sdk_mutex_is_owned(const uint32_t *lock);
extern bool sdk_mutex_trylock(uint32_t *lock);
extern _Noreturn void unexpected_default(void);

int initialize_pthread_mutex(struct SdkPthreadMutex *mutex, const uint32_t *attributes) {
    uint32_t options = attributes ? *attributes : 0;
    uint32_t type = options & 3;
    if (type > PthreadMutex_ErrorCheck || (options & 0x80))
        return EINVAL;
    mutex->type = (uint8_t)type;
    mutex->initialized = 1;
    mutex->depth = 0;
    initialize_sdk_mutex(&mutex->lock);
    return 0;
}

int destroy_pthread_mutex(struct SdkPthreadMutex *mutex) {
    mutex->initialized = 0;
    return 0;
}

int lock_pthread_mutex(struct SdkPthreadMutex *mutex) {
    unsigned type = mutex->type;
    bool owned = sdk_mutex_is_owned(&mutex->lock);
    if (type > PthreadMutex_ErrorCheck)
        return EINVAL;
    if (owned) {
        if (type == PthreadMutex_ErrorCheck)
            return EDEADLK;
        if (type == PthreadMutex_Normal)
            abort_without_message();
        if (mutex->depth == UINT16_MAX)
            return EAGAIN;
    } else {
        sdk_mutex_lock(&mutex->lock);
    }
    ++mutex->depth;
    return 0;
}

int try_lock_pthread_mutex(struct SdkPthreadMutex *mutex) {
    unsigned type = mutex->type;
    bool owned = sdk_mutex_is_owned(&mutex->lock);
    if (type > PthreadMutex_ErrorCheck)
        return EINVAL;
    if (owned) {
        if (type != PthreadMutex_Recursive)
            return EBUSY;
        if (mutex->depth == UINT16_MAX)
            return EAGAIN;
    } else if (!sdk_mutex_trylock(&mutex->lock)) {
        return EBUSY;
    }
    ++mutex->depth;
    return 0;
}

int unlock_pthread_mutex(struct SdkPthreadMutex *mutex) {
    unsigned type = mutex->type;
    if (type > PthreadMutex_ErrorCheck)
        return EINVAL;
    if (type != PthreadMutex_Normal && !sdk_mutex_is_owned(&mutex->lock))
        return EPERM;
    if (--mutex->depth == 0)
        sdk_mutex_unlock(&mutex->lock);
    return 0;
}

int run_pthread_once(uint32_t *control, StartupCallback callback) {
    if (__atomic_load_n(control, __ATOMIC_ACQUIRE) == PthreadOnce_Complete)
        return 0;
    sdk_recursive_mutex_lock(&sdk_pthread_once_mutex);
    switch (__atomic_load_n(control, __ATOMIC_RELAXED)) {
    case PthreadOnce_New:
        __atomic_store_n(control, PthreadOnce_Running, __ATOMIC_RELAXED);
        callback();
        __atomic_store_n(control, PthreadOnce_Complete, __ATOMIC_RELEASE);
        break;
    case PthreadOnce_Running:
        abort_without_message();
    case PthreadOnce_Complete:
        break;
    default:
        unexpected_default();
    }
    sdk_recursive_mutex_unlock(&sdk_pthread_once_mutex);
    return 0;
}

void *get_pthread_specific(uint32_t key) {
    if (key >= 128)
        return NULL;
    const struct PthreadValueTable *table = *(const struct PthreadValueTable **)(horizon_tls() + 0x1e0);
    if (!table || table == &sdk_pthread_empty_values)
        return NULL;
    uint64_t generation = table->entries[key].generation;
    if (!(generation & 1) || generation != sdk_pthread_keys.entries[key].generation)
        return NULL;
    return table->entries[key].value;
}
