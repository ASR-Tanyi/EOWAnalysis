#include "scheduler.h"

extern _Noreturn void f_70003358d0(void);
extern void *move_block_pointers(void *, const void *, size_t) __asm__("memmove");

static inline void append_block(struct BlockDeque *deque, void *block) {
    if (deque->end == deque->limit) {
        size_t spare = deque->begin - deque->allocation;
        size_t shift = (spare + 1) / 2;
        size_t count = deque->end - deque->begin;
        if (count)
            move_block_pointers(deque->begin - shift, deque->begin, count * sizeof(*deque->begin));
        deque->begin -= shift;
        deque->end -= shift;
    }
    *deque->end++ = block;
}

static inline __attribute__((always_inline)) void add_back_block(
    struct BlockDeque *deque, size_t entries_per_block, size_t block_bytes) {
    if (deque->first >= entries_per_block) {
        deque->first -= entries_per_block;
        void *block = *deque->begin++;
        append_block(deque, block);
        return;
    }

    size_t blocks = deque->begin == deque->end ? 0 : deque->end - deque->begin;
    size_t capacity = deque->allocation ? deque->limit - deque->allocation : 0;
    if (blocks < capacity) {
        void *block = _Znwm(block_bytes);
        if (deque->end == deque->limit) {
            *--deque->begin = block;
            block = *deque->begin++;
        }
        append_block(deque, block);
        return;
    }

    if (capacity > SIZE_MAX / (2 * sizeof(*deque->allocation)))
        f_70003358d0();
    size_t new_capacity = capacity ? 2 * capacity : 1;
    void **map = _Znwm(new_capacity * sizeof(*map));
    map[blocks] = _Znwm(block_bytes);
    for (size_t i = blocks; i; --i)
        map[i - 1] = deque->begin[i - 1];
    void **old = deque->allocation;
    deque->allocation = map;
    deque->begin = map;
    deque->end = map + blocks + 1;
    deque->limit = map + new_capacity;
    if (old)
        _ZdlPv(old);
}

void f_7000356060(struct BlockDeque *changes) {
    add_back_block(changes, CHANGES_PER_BLOCK, CHANGES_PER_BLOCK * sizeof(struct SchedulerChange));
}

void f_70003578d0(struct BlockDeque *jobs) {
    add_back_block(jobs, CALLABLES_PER_BLOCK, CALLABLES_PER_BLOCK * sizeof(struct VoidFunction));
}
