#include "os.h"

extern void initialize_tinymt(void *state, const uint32_t *seed, size_t words);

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
    initialize_tinymt(bytes + 4, seed.words, 4);
}
