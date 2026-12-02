#include "os.h"

#include <stdatomic.h>

struct ErrorClient;
struct ErrorClientVtable {
    void (*slot0)(struct ErrorClient *);
    void (*release)(struct ErrorClient *);
};
struct ErrorClient {
    const struct ErrorClientVtable *vtable;
};

struct ErrorContextWriter {
    _Atomic uint8_t initialized;
    uint32_t init_lock;
    uintptr_t work_arguments[3];
    struct ErrorClient *service;
    uint32_t service_lock;
    uint32_t references;
    void (*service_dispatch)(void);
    void *service_state;
    unsigned char local_service_state[];
};

struct ErrorContextRequest {
    void *state;
    const char *name;
    uintptr_t flags;
};

typedef void (*HipcErrorHandler)(void);

_Static_assert(offsetof(struct ErrorContextWriter, service_lock) == 0x28, "error context service lock");
_Static_assert(offsetof(struct ErrorContextWriter, local_service_state) == 0x40, "error context service state");

STARTUP_LOCAL extern struct ErrorContextWriter sdk_error_context_writer;
STARTUP_LOCAL extern unsigned char sdk_error_work_buffer[];
STARTUP_LOCAL extern const char sdk_error_context_service_name[];
STARTUP_LOCAL extern HipcErrorHandler sdk_hipc_client_error_handler;

extern uint32_t open_error_context_service(const struct ErrorContextRequest *request, struct ErrorClient **out);
extern void initialize_error_context_work_buffer(void *buffer);
extern void error_context_service_dispatch(void);
extern void handle_error_context_hipc_error(void);
void set_hipc_error_handler_on_client(HipcErrorHandler handler);

void initialize_error_context_writer(void) {
    struct ErrorContextWriter *writer = &sdk_error_context_writer;
    sdk_mutex_lock(&writer->init_lock);
    if (!(atomic_load_explicit(&writer->initialized, memory_order_acquire) & 1)) {
        struct ErrorContextRequest request = {writer->local_service_state, sdk_error_context_service_name, 0};
        sdk_mutex_lock(&writer->service_lock);
        if (writer->references) {
            if (!writer->service_dispatch) {
                writer->service_dispatch = error_context_service_dispatch;
                writer->service_state = writer->local_service_state;
            }
            ++writer->references;
        } else {
            struct ErrorClient *service = NULL;
            uint32_t result = open_error_context_service(&request, &service);
            if (result) {
                if (service)
                    service->vtable->release(service);
                sdk_mutex_unlock(&writer->service_lock);
                if ((result & 0x3fffff) != 0x1015)
                    abort_with_result(&result);
                sdk_mutex_unlock(&writer->init_lock);
                return;
            }
            writer->references = 1;
            writer->service = service;
            writer->service_dispatch = error_context_service_dispatch;
            writer->service_state = writer->local_service_state;
        }
        sdk_mutex_unlock(&writer->service_lock);
        initialize_error_context_work_buffer(sdk_error_work_buffer);
        writer->work_arguments[0] = *(const uintptr_t *)(sdk_error_work_buffer + 0x18);
        writer->work_arguments[1] = *(const uintptr_t *)(sdk_error_work_buffer + 0x30);
        writer->work_arguments[2] = *(const uintptr_t *)(sdk_error_work_buffer + 0x38);
        set_hipc_error_handler_on_client(handle_error_context_hipc_error);
        atomic_store_explicit(&writer->initialized, 1, memory_order_release);
    }
    sdk_mutex_unlock(&writer->init_lock);
}

void set_hipc_error_handler_on_client(HipcErrorHandler handler) {
    sdk_hipc_client_error_handler = handler;
}
