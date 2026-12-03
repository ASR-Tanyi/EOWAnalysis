#include "tls_heap.h"

#include <errno.h>
#include <string.h>

enum TlsHeapSpanKind { TlsHeapSpan_Free = 2, TlsHeapSpan_Metadata = 3 };

STARTUP_LOCAL extern uint32_t sdk_nlib_threadpool_key;
extern int nlib_threadpool_notify(int event, int waiting);

static uintptr_t round_up_page(uintptr_t address) {
    return (address + TlsHeapPageSize - 1) & ~(uintptr_t)(TlsHeapPageSize - 1);
}

static void initialize_span(struct TlsHeapSpan *span, enum TlsHeapSpanKind kind) {
    span->next = NULL;
    span->previous_link = NULL;
    span->flags = 0;
    span->size_class = 0;
    span->kind = (uint8_t)kind;
    span->used_units = 0;
    span->free_units = NULL;
}

static void set_span_range(struct TlsHeapCentral *heap, struct TlsHeapSpan *span, uintptr_t begin, size_t pages) {
    span->begin = begin;
    span->pages = pages;
    size_t offset = (begin - (uintptr_t)heap) / TlsHeapPageSize;
    heap->page_spans[offset] = span;
    heap->page_spans[offset + pages - 1] = span;
}

int init_tls_central_heap(struct TlsHeapCentral *heap, void *memory, size_t size, bool virtual_backing,
                          bool zero_size_sentinel) {
    int result = initialize_pthread_mutex(&heap->mutex, NULL);
    if (result)
        return result;

    uintptr_t begin = (uintptr_t)memory;
    uintptr_t end = begin + size;
    size_t pages = size / TlsHeapPageSize;
    size_t header_offset = offsetof(struct TlsHeapCentral, available_span_pages);
    memset(&heap->available_span_pages, 0, sizeof(*heap) - header_offset);
    heap->page_count = pages;
    heap->page_spans = (void *)(begin + sizeof(*heap));
    heap->page_tags = (void *)(heap->page_spans + pages);
    uintptr_t tables_end = (uintptr_t)(heap->page_tags + pages);
    heap->mapped_pages = NULL;
    if (virtual_backing) {
        size_t bitmap_size = round_up_page(end) / TlsHeapPageSize - begin / TlsHeapPageSize;
        heap->mapped_pages = (void *)tables_end;
        tables_end += bitmap_size;
        uintptr_t mapped_end = round_up_page(tables_end) + TlsHeapPageSize;
        size_t mapped_bytes = mapped_end - begin;
        result = nlib_physical_alloc(begin, mapped_bytes < size ? mapped_bytes : size, 3);
        if (result) {
            destroy_pthread_mutex(&heap->mutex);
            heap->page_count = 0;
            return result;
        }
        memset(heap->mapped_pages, 0, bitmap_size);
        memset(heap->mapped_pages, 1, mapped_end / TlsHeapPageSize - begin / TlsHeapPageSize);
    }

    memset(heap->page_spans, 0, pages * sizeof(*heap->page_spans));
    memset(heap->page_tags, 0, pages);
    uintptr_t span_page_address = round_up_page(tables_end);
    struct TlsHeapSpanPage *span_page = (void *)span_page_address;
    span_page->next = heap->available_span_pages;
    span_page->previous_link = &heap->available_span_pages;
    if (span_page->next)
        span_page->next->previous_link = &span_page->next;
    heap->available_span_pages = span_page;
    span_page->occupied_slots = UINT64_C(0x1fffffff);
    span_page->available = 35;
    span_page->active = 0;
    initialize_span(&span_page->page_span, 0);
    span_page->page_span.begin = 0;
    span_page->page_span.pages = 0;

    uintptr_t free_begin = span_page_address + TlsHeapPageSize;
    if (free_begin >= end)
        return EINVAL;

    struct TlsHeapSpan *free_span = &span_page->slots[0];
    struct TlsHeapSpan *header_span = &span_page->slots[1];
    span_page->active = 1;
    span_page->available -= 2;
    span_page->occupied_slots |= UINT64_C(3) << 62;
    initialize_span(free_span, TlsHeapSpan_Free);
    initialize_span(header_span, TlsHeapSpan_Metadata);
    span_page->page_span.kind = TlsHeapSpan_Metadata;
    size_t free_pages = (end - free_begin) / TlsHeapPageSize;
    set_span_range(heap, header_span, begin, (span_page_address - begin) / TlsHeapPageSize);
    set_span_range(heap, &span_page->page_span, span_page_address, 1);
    set_span_range(heap, free_span, free_begin, free_pages);

    size_t bin = free_pages > 255 ? 255 : free_pages - 1;
    free_span->previous_link = &heap->free_by_size[bin];
    free_span->next = heap->free_by_size[bin];
    if (free_span->next)
        free_span->next->previous_link = &free_span->next;
    heap->free_by_size[bin] = free_span;
    heap->free_bitmap[bin / 64] |= UINT64_C(1) << (bin % 64);

    heap->virtual_backing = virtual_backing;
    heap->cache_count = 1;
    size_t cache_limit = pages * 512;
    if (cache_limit > 0x200000)
        cache_limit = 0x200000;
    heap->initial_cache_limit = (uint32_t)cache_limit;
    heap->cache_limit = (uint32_t)cache_limit;
    heap->malloc0 = zero_size_sentinel ? TlsHeapPageSize : 0;
    return 0;
}

void lock_tls_central_heap_slow(struct TlsHeapCentral *heap) {
    for (unsigned attempt = 0; attempt < 600; ++attempt) {
        __asm__ volatile("yield");
        if (!(__atomic_load_n(&heap->contended, __ATOMIC_RELAXED) & 1) && !try_lock_pthread_mutex(&heap->mutex))
            return;
    }
    nlib_threadpool_notify(1, 1);
    lock_pthread_mutex(&heap->mutex);
    nlib_threadpool_notify(1, 0);
    __atomic_store_n(&heap->contended, 1, __ATOMIC_RELAXED);
}

int nlib_threadpool_notify(int event, int waiting) {
    if (event != 1)
        return EINVAL;
    if (sdk_nlib_threadpool_key == UINT32_MAX)
        return 0;
    unsigned char *threadpool = get_pthread_specific(sdk_nlib_threadpool_key);
    if (threadpool)
        *(uint32_t *)(threadpool + 0x24) = waiting != 0;
    return 0;
}
