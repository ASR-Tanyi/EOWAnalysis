#include "os.h"
#include "lmem.h"

#include <stdatomic.h>
#include <string.h>

struct ContextSeries {
    uint32_t descriptor;
    uint32_t reserved04;
    uintptr_t state[4];
};

struct ContextSeriesStorage {
    struct ContextSeries *series;
    size_t series_count;
    void *scratch;
    size_t scratch_count;
};

struct ContextSeriesArray {
    struct SdkRecursiveMutex mutex;
    struct ContextSeriesStorage storage;
};

struct ContextUnitAllocator {
    const uintptr_t *vtable;
    struct LmemHeap *heap;
    size_t block_size;
    int alignment;
    uint32_t reserved1c;
    unsigned char buffer[0x1000];
    struct LmemUnitHeap header;
};

struct ContextExpAllocator {
    const uintptr_t *vtable;
    struct LmemHeap *heap;
    unsigned char buffer[0x4000];
};

struct ContextMixinAllocator {
    const uintptr_t *vtable;
    struct ContextUnitAllocator *unit;
    struct ContextExpAllocator *exp;
    size_t block_size;
};

struct ErrorContextWorkBuffer {
    uint8_t initialized;
    struct ContextSeries *series;
    void *scratch;
    struct ContextSeriesArray *series_array;
    struct ContextUnitAllocator *unit;
    struct ContextExpAllocator *exp;
    struct ContextMixinAllocator *mixin;
    struct ContextExpAllocator *reserve;
    struct ContextSeries local_series[16];
    unsigned char local_scratch[0xe00];
    struct ContextSeriesArray local_series_array;
    struct ContextUnitAllocator local_unit;
    struct ContextExpAllocator local_exp;
    struct ContextMixinAllocator local_mixin;
    struct ContextExpAllocator local_reserve;
};

struct ContextWriterAccessor {
    struct ContextSeriesArray *series_array;
    struct ContextMixinAllocator *mixin;
    struct ContextExpAllocator *reserve;
};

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
    struct ContextWriterAccessor accessor;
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

typedef void (*HipcErrorHandler)(uint32_t result);

_Static_assert(offsetof(struct ErrorContextWriter, service_lock) == 0x28, "error context service lock");
_Static_assert(offsetof(struct ErrorContextWriter, local_service_state) == 0x40, "error context service state");
_Static_assert(offsetof(struct ErrorContextWorkBuffer, local_series) == 0x40, "context series storage");
_Static_assert(offsetof(struct ErrorContextWorkBuffer, local_unit) == 0x10e8, "context unit allocator");
_Static_assert(offsetof(struct ErrorContextWorkBuffer, local_reserve) == 0x61c8, "context reserve allocator");

STARTUP_LOCAL extern struct ErrorContextWriter sdk_error_context_writer;
STARTUP_LOCAL extern struct ErrorContextWorkBuffer sdk_error_work_buffer;
STARTUP_LOCAL extern const char sdk_error_context_service_name[];
STARTUP_LOCAL extern HipcErrorHandler sdk_hipc_client_error_handler;
STARTUP_LOCAL extern const uintptr_t *sdk_context_unit_vtable_slot;
STARTUP_LOCAL extern const uintptr_t *sdk_context_exp_vtable_slot;
STARTUP_LOCAL extern const uintptr_t *sdk_context_mixin_vtable_slot;

extern uint32_t open_error_context_service(const struct ErrorContextRequest *request, struct ErrorClient **out);
extern void initialize_error_context_work_buffer(struct ErrorContextWorkBuffer *buffer);
extern void error_context_service_dispatch(void);
extern void handle_error_context_hipc_error(uint32_t result);
extern void attach_context_series_storage(struct ContextSeriesArray *array, struct ContextSeriesStorage *storage);
extern uint32_t get_context_descriptor_from_result(uint32_t result);
extern void inherit_registered_context_descriptor(const struct ContextWriterAccessor *accessor,
                                                  uint32_t descriptor, uint32_t result);
extern void inherit_context_descriptor_impl(struct ContextSeriesArray *array, uint32_t descriptor, uint32_t result);
extern void create_context_series(struct ContextSeriesArray *array, uint32_t descriptor, uint32_t result);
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
        initialize_error_context_work_buffer(&sdk_error_work_buffer);
        writer->accessor.series_array = sdk_error_work_buffer.series_array;
        writer->accessor.mixin = sdk_error_work_buffer.mixin;
        writer->accessor.reserve = sdk_error_work_buffer.reserve;
        set_hipc_error_handler_on_client(handle_error_context_hipc_error);
        atomic_store_explicit(&writer->initialized, 1, memory_order_release);
    }
    sdk_mutex_unlock(&writer->init_lock);
}

void set_hipc_error_handler_on_client(HipcErrorHandler handler) {
    sdk_hipc_client_error_handler = handler;
}

void attach_context_series_storage(struct ContextSeriesArray *array, struct ContextSeriesStorage *storage) {
    sdk_recursive_mutex_lock(&array->mutex);
    struct ContextSeriesStorage previous = array->storage;
    array->storage = *storage;
    *storage = previous;
    sdk_recursive_mutex_unlock(&array->mutex);
}

void initialize_error_context_work_buffer(struct ErrorContextWorkBuffer *buffer) {
    const size_t block_size = 0x40;
    const int alignment = 8;
    const size_t series_count = sizeof(buffer->local_series) / sizeof(*buffer->local_series);
    struct ContextSeries *series = buffer->local_series;
    memset(series, 0, 0x268);
    for (size_t i = 0; i < series_count; ++i)
        series[i].descriptor = UINT32_MAX;
    series[series_count - 1].state[1] = 0;
    series[series_count - 1].state[2] = 0;
    series[series_count - 1].state[3] = 0;
    buffer->series = series;
    memset(buffer->local_scratch, 0, sizeof(buffer->local_scratch));
    buffer->scratch = buffer->local_scratch;
    buffer->series_array = &buffer->local_series_array;
    *buffer->series_array = (struct ContextSeriesArray){0};

    struct ContextUnitAllocator *unit = &buffer->local_unit;
    const uintptr_t *unit_vtable = sdk_context_unit_vtable_slot + 2;
    unit->vtable = unit_vtable;
    unit->heap = create_unit_heap(unit->buffer, sizeof(unit->buffer), block_size, 0, alignment, &unit->header);
    unit->block_size = block_size;
    unit->alignment = alignment;
    unit->vtable = unit_vtable;
    buffer->unit = unit;

    struct ContextExpAllocator *exp = &buffer->local_exp;
    const uintptr_t *exp_vtable = sdk_context_exp_vtable_slot + 2;
    exp->vtable = exp_vtable;
    exp->heap = create_exp_heap(exp->buffer, sizeof(exp->buffer), 0);
    exp->vtable = exp_vtable;
    buffer->exp = exp;
    struct ContextMixinAllocator *mixin = &buffer->local_mixin;
    *mixin = (struct ContextMixinAllocator){sdk_context_mixin_vtable_slot + 2, buffer->unit, exp, block_size};
    buffer->mixin = mixin;

    struct ContextExpAllocator *reserve = &buffer->local_reserve;
    reserve->vtable = exp_vtable;
    reserve->heap = create_exp_heap(reserve->buffer, sizeof(reserve->buffer), 0);
    reserve->vtable = exp_vtable;
    buffer->reserve = reserve;

    struct ContextSeriesStorage storage = {buffer->series, series_count, buffer->scratch, block_size};
    attach_context_series_storage(buffer->series_array, &storage);
    buffer->initialized = 1;
}

uint32_t get_context_descriptor_from_result(uint32_t result) {
    uint32_t descriptor = (result >> 22) & 0x1ff;
    if ((int32_t)result >= 0 || !descriptor)
        return UINT32_MAX;
    return descriptor;
}

void inherit_context_descriptor_impl(struct ContextSeriesArray *array, uint32_t descriptor, uint32_t result) {
    create_context_series(array, descriptor, result);
}

void inherit_registered_context_descriptor(const struct ContextWriterAccessor *accessor,
                                           uint32_t descriptor, uint32_t result) {
    if (descriptor != UINT32_MAX)
        inherit_context_descriptor_impl(accessor->series_array, descriptor, result);
}

void handle_error_context_hipc_error(uint32_t result) {
    uint32_t descriptor = get_context_descriptor_from_result(result);
    struct ErrorContextWriter *writer = &sdk_error_context_writer;
    if (descriptor != UINT32_MAX && (atomic_load_explicit(&writer->initialized, memory_order_acquire) & 1))
        inherit_registered_context_descriptor(&writer->accessor, descriptor, result);
}
