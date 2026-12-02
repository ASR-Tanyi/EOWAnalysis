#include "../include/rtld.h"

static uint32_t elf_hash(const char *name) {
    uint32_t hash = 0;
    for (const unsigned char *p = (const unsigned char *)name; *p; ++p) {
        hash = (hash << 4) + *p;
        hash = (hash & 0x0fffffff) ^ ((hash >> 28) << 4);
    }
    return hash;
}

static uint32_t gnu_hash(const char *name) {
    uint32_t hash = 5381;
    for (const unsigned char *p = (const unsigned char *)name; *p; ++p)
        hash = hash * 33 + *p;
    return hash;
}

const struct RtldSym *lookup_module_symbol(const struct RtldModule *module, const char *name) {
    if (!(module->flags & 0x10)) {
        const uint32_t *buckets = module->hash_words;
        const uint32_t *chains = (const uint32_t *)module->chain_or_bloom_words;
        uint32_t i = buckets[elf_hash(name) % module->bucket_count_or_gnu_header];
        for (; i; i = chains[i]) {
            const struct RtldSym *sym = &module->symbols[i];
            if ((sym->info & 15) != 4 && sym->section != 0 && sym->section != 0xfff2
                    && compare_c_strings(name, module->strings + sym->name) == 0)
                return sym;
        }
        return NULL;
    }

    const uint64_t *bloom = module->hash_words;
    const uint32_t *header = (const uint32_t *)module->bucket_count_or_gnu_header;
    uint32_t bloom_words = (uint32_t)module->chain_or_bloom_words;
    uint32_t hash = gnu_hash(name);
    uint32_t shifted = hash >> (module->chain_count_or_gnu_shift & 31);
    uint64_t mask = (UINT64_C(1) << (hash & 63)) | (UINT64_C(1) << (shifted & 63));
    if (mask & ~bloom[hash / 64 & (bloom_words - 1)])
        return NULL;

    const uint32_t *buckets = (const uint32_t *)(bloom + bloom_words);
    const uint32_t *chains = buckets + header[0];
    uint32_t i = buckets[hash % header[0]];
    if (i < header[1])
        return NULL;
    for (;; ++i) {
        uint32_t entry = chains[i - header[1]];
        const struct RtldSym *sym = &module->symbols[i];
        if ((entry ^ hash) <= 1 && compare_c_strings(name, module->strings + sym->name) == 0)
            return sym;
        if (entry & 1)
            return NULL;
    }
}

uintptr_t lookup_global_symbol(const char *name) {
    return lookup_auto_module_symbol(name);
}
