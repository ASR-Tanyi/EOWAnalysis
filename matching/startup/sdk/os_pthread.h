#ifndef EOW_MATCHING_SDK_PTHREAD_H
#define EOW_MATCHING_SDK_PTHREAD_H

#include "../include/startup.h"

struct SdkPthreadMutex {
    uint8_t initialized;
    uint8_t type;
    uint16_t depth;
    uint32_t lock;
};

int initialize_pthread_mutex(struct SdkPthreadMutex *mutex, const uint32_t *attributes);
int lock_pthread_mutex(struct SdkPthreadMutex *mutex);
int try_lock_pthread_mutex(struct SdkPthreadMutex *mutex);
int unlock_pthread_mutex(struct SdkPthreadMutex *mutex);
int destroy_pthread_mutex(struct SdkPthreadMutex *mutex);
int run_pthread_once(uint32_t *control, StartupCallback callback);
void *get_pthread_specific(uint32_t key);

#endif
