#include "../include/startup.h"

typedef uint32_t Word __attribute__((may_alias));
typedef uint64_t DoubleWord __attribute__((may_alias));

void *fill_bytes(void *dest, int fill, size_t size) {
    if (size == 0)
        return dest;

    unsigned char *front = dest;
    unsigned char *end = front + size;
    unsigned char byte = (unsigned char)fill;
    front[0] = byte;
    end[-1] = byte;
    if (size < 3)
        return dest;
    front[1] = byte;
    front[2] = byte;
    end[-2] = byte;
    end[-3] = byte;
    if (size < 7)
        return dest;
    front[3] = byte;
    end[-4] = byte;
    if (size < 9)
        return dest;

    size_t align = -(uintptr_t)front & 3;
    front += align;
    size = (size - align) & ~(size_t)3;
    end = front + size;
    uint32_t word = byte * UINT32_C(0x01010101);
    ((Word *)front)[0] = word;
    ((Word *)end)[-1] = word;
    if (size < 9)
        return dest;
    ((Word *)front)[1] = word;
    ((Word *)front)[2] = word;
    ((Word *)end)[-3] = word;
    ((Word *)end)[-2] = word;
    if (size < 25)
        return dest;

    size_t head = 24 | ((uintptr_t)front & 4);
    ((Word *)front)[3] = word;
    ((Word *)front)[4] = word;
    ((Word *)front)[5] = word;
    ((Word *)front)[6] = word;
    ((Word *)end)[-7] = word;
    ((Word *)end)[-6] = word;
    ((Word *)end)[-5] = word;
    ((Word *)end)[-4] = word;
    size -= head;
    DoubleWord *cursor = (DoubleWord *)(front + head);
    uint64_t wide = ((uint64_t)word << 32) | word;
    while (size >= 32) {
        cursor[0] = wide;
        cursor[1] = wide;
        cursor[2] = wide;
        cursor[3] = wide;
        cursor += 4;
        size -= 32;
    }
    return dest;
}

size_t c_string_length(const char *str) {
    const unsigned char *const start = (const unsigned char *)str;
    const unsigned char *cursor = start;
    while ((uintptr_t)cursor & 7) {
        if (*cursor == 0)
            return cursor - start;
        ++cursor;
    }

    /* The loader passes mapped, NUL-terminated image strings. Aligned word
     * loads can include the bytes following the terminator in that word.
     */
    const DoubleWord *words = (const DoubleWord *)cursor;
    uint64_t word;
    do {
        word = *words++;
    } while (((word - UINT64_C(0x0101010101010101)) & ~word & UINT64_C(0x8080808080808080)) == 0);
    cursor = (const unsigned char *)(words - 1);
    while (*cursor)
        ++cursor;
    return cursor - start;
}

int compare_c_strings(const char *a, const char *b) {
    const unsigned char *left = (const unsigned char *)a;
    const unsigned char *right = (const unsigned char *)b;
    if (((uintptr_t)left ^ (uintptr_t)right) & 7) {
        while (*left && *left == *right) {
            ++left;
            ++right;
        }
        return (int)*left - (int)*right;
    }
    while ((uintptr_t)left & 7) {
        unsigned char first = *left++;
        unsigned char second = *right++;
        if (!first || first != second)
            return (int)first - (int)second;
    }
    if (!*left || *left != *right)
        return (int)*left - (int)*right;

    const DoubleWord *left_words = (const DoubleWord *)left;
    const DoubleWord *right_words = (const DoubleWord *)right;
    uint64_t first, second, different, stop;
    do {
        first = *left_words++;
        second = *right_words++;
        different = first ^ second;
        uint64_t zero = (first - UINT64_C(0x0101010101010101)) & ~first & UINT64_C(0x8080808080808080);
        stop = different | zero;
    } while (!stop);
    if (!different)
        return 0;
    unsigned shift = __builtin_ctzll(stop) & ~7u;
    return (int)(uint8_t)(first >> shift) - (int)(uint8_t)(second >> shift);
}

__attribute__((noinline))
void *move_bytes(void *dest, const void *src, size_t size) {
    unsigned char *out = dest;
    const unsigned char *in = src;
    if ((uintptr_t)out - (uintptr_t)in < size) {
        for (size_t i = size; i; --i)
            out[i - 1] = in[i - 1];
    } else {
        for (size_t i = 0; i < size; ++i)
            out[i] = in[i];
    }
    return dest;
}

void *branch_to_move_bytes(void *dest, const void *src, size_t size) {
    return move_bytes(dest, src, size);
}
