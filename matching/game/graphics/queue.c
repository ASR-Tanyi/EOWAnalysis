#include "../abi.h"

struct QueueOwner {
    const void *device;
    void *queue;
};

extern void (*nvn_queue_finish)(void *);

void f_700032ca20(const struct QueueOwner *owner) {
    nvn_queue_finish(owner->queue);
}
