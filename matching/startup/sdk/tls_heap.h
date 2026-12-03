#ifndef EOW_MATCHING_SDK_TLS_HEAP_H
#define EOW_MATCHING_SDK_TLS_HEAP_H

#include "os_pthread.h"

enum { TlsHeapPageSize = 0x1000 };

struct TlsHeapSpan {
    struct TlsHeapSpan *next;
    struct TlsHeapSpan **previous_link;
    uint16_t flags;
    uint8_t size_class;
    uint8_t kind;
    uint32_t used_units;
    uintptr_t begin;
    size_t pages;
    void *free_units;
    unsigned char reserved30[0x40];
};

struct TlsHeapSpanPage {
    struct TlsHeapSpanPage *next;
    struct TlsHeapSpanPage **previous_link;
    uint64_t occupied_slots;
    uint16_t available;
    uint8_t active;
    struct TlsHeapSpan page_span;
    struct TlsHeapSpan slots[35];
};

struct TlsHeapCentral {
    size_t page_count;
    struct TlsHeapSpan **page_spans;
    uint8_t *page_tags;
    uint8_t *mapped_pages;
    uint32_t cache_count;
    uint32_t initial_cache_limit;
    uint32_t cache_limit;
    uint8_t virtual_backing;
    uintptr_t malloc0;
    struct SdkPthreadMutex mutex;
    uint8_t contended;
    struct TlsHeapSpanPage *available_span_pages;
    struct TlsHeapSpanPage *full_span_pages;
    struct TlsHeapSpan *free_by_size[256];
    uint64_t free_bitmap[4];
    unsigned char reserved878[0x1c8];
};

_Static_assert(offsetof(struct TlsHeapCentral, mutex) == 0x38, "central TLS heap mutex");
_Static_assert(offsetof(struct TlsHeapCentral, contended) == 0x40, "central TLS heap contention flag");
_Static_assert(offsetof(struct TlsHeapCentral, available_span_pages) == 0x48, "central TLS heap descriptor pages");
_Static_assert(offsetof(struct TlsHeapCentral, free_bitmap) == 0x858, "central TLS heap free span bitmap");
_Static_assert(sizeof(struct TlsHeapCentral) == 0xa40, "central TLS heap header");
_Static_assert(offsetof(struct TlsHeapSpan, begin) == 0x18, "central TLS heap span address");
_Static_assert(sizeof(struct TlsHeapSpan) == 0x70, "central TLS heap span");
_Static_assert(offsetof(struct TlsHeapSpanPage, slots) == 0x90, "central TLS heap descriptor slots");

int init_tls_central_heap(struct TlsHeapCentral *heap, void *memory, size_t size, bool virtual_backing,
                          bool zero_size_sentinel);
void lock_tls_central_heap_slow(struct TlsHeapCentral *heap);
int nlib_virtual_alloc(uintptr_t *address, size_t size);
int nlib_virtual_free(uintptr_t address, size_t size);
int nlib_physical_alloc(uintptr_t address, size_t size, uint32_t permissions);

#endif
