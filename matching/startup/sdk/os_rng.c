#include "os.h"

struct TinyMt {
    uint32_t state[4];
};

extern void finalize_tinymt_initialization(struct TinyMt *rng);

void finalize_tinymt_initialization(struct TinyMt *rng) {
    uint32_t a = rng->state[0], b = rng->state[1], c = rng->state[2], d = rng->state[3];
    if (((a & 0x7fffffff) | b | c | d) == 0) {
        a = 'T';
        b = 'I';
        c = 'N';
        d = 'Y';
    }
    for (unsigned i = 0; i < 8; ++i) {
        uint32_t x = (a & 0x7fffffff) ^ b ^ c;
        x ^= x << 1;
        uint32_t y = d ^ (d >> 1) ^ x;
        uint32_t mask = -(y & 1);
        a = b;
        b = c ^ (mask & UINT32_C(0x8f7011ee));
        c = x ^ (y << 10) ^ (mask & UINT32_C(0xfc78ff1f));
        d = y;
    }
    *rng = (struct TinyMt){{a, b, c, d}};
}

void initialize_tinymt(struct TinyMt *rng, const uint32_t *seed, int words) {
    uint32_t *state = rng->state;
    state[0] = UINT32_C(0x4033604e) + (uint32_t)words;
    state[1] = UINT32_C(0xcfa3723c);
    state[2] = UINT32_C(0x3cac5f6d) + (uint32_t)words;
    state[3] = UINT32_C(0x3793fdff);

    int rounds = words > 7 ? words : 7;
    for (int i = 0; i < rounds; ++i) {
        unsigned cursor = (i + 1) & 3;
        unsigned next = (cursor + 1) & 3;
        unsigned lag = (cursor + 2) & 3;
        uint32_t mixed = state[cursor] ^ state[next] ^ state[(cursor + 3) & 3];
        mixed = (mixed ^ (mixed >> 27)) * UINT32_C(1664525);
        uint32_t value = mixed + cursor + (i < words ? seed[i] : 0);
        state[cursor] = value;
        state[next] += mixed;
        state[lag] += value;
    }

    for (unsigned i = 0; i < 4; ++i) {
        unsigned cursor = ((unsigned)rounds + 1 + i) & 3;
        unsigned next = (cursor + 1) & 3;
        unsigned lag = (cursor + 2) & 3;
        uint32_t mixed = state[cursor] + state[next] + state[(cursor + 3) & 3];
        mixed = (mixed ^ (mixed >> 27)) * UINT32_C(1566083941);
        uint32_t value = mixed - cursor;
        state[cursor] = value;
        state[next] ^= mixed;
        state[lag] ^= value;
    }
    finalize_tinymt_initialization(rng);
}

void construct_rng_manager(void *storage) {
    unsigned char *bytes = storage;
    construct_critical_section(storage);

    union {
        uint32_t result;
        uint32_t words[4];
    } seed;
    uint64_t entropy[2];
    seed.result = svc_get_info(&entropy[0], HorizonInfo_Entropy, 0, 2);
    if (seed.result)
        abort_with_result(&seed.result);
    seed.result = svc_get_info(&entropy[1], HorizonInfo_Entropy, 0, 3);
    if (seed.result)
        abort_with_result(&seed.result);
    __builtin_memcpy(seed.words, entropy, sizeof(entropy));
    initialize_tinymt((void *)(bytes + 4), seed.words, 4);
}
