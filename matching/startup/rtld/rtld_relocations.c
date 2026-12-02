#include "../include/rtld.h"

enum {
    DT_NULL = 0,
    DT_RELA = 7,
    DT_RELAENT = 9,
    DT_RELENT = 19,
    DT_RELRSZ = 35,
    DT_RELR = 36,
    DT_RELRENT = 37,
    DT_RELACOUNT = 0x6ffffff9,
    DT_RELCOUNT = 0x6ffffffa,
    R_AARCH64_RELATIVE = 1027,
};

STARTUP_LOCAL extern const char rtld_fix_relative_rel_message[];

static inline void apply_relr(uintptr_t base, const uint64_t *entries, size_t bytes) {
    if (!entries)
        return;
    uintptr_t next = 0;
    for (size_t i = 0; i < bytes / sizeof(*entries); ++i) {
        uint64_t entry = entries[i];
        if (entry & 1) {
            for (uint64_t bits = entry >> 1; bits; bits &= bits - 1) {
                uintptr_t *slot = (uintptr_t *)(next + sizeof(*slot) * __builtin_ctzll(bits));
                *slot += base;
            }
            next += 63 * sizeof(uintptr_t);
        } else {
            uintptr_t *slot = (uintptr_t *)(base + entry);
            *slot += base;
            next = (uintptr_t)(slot + 1);
        }
    }
}

void apply_loader_self_relocations(uintptr_t base, const struct RtldDyn *dynamic) {
    const struct RtldRela *rela = NULL;
    const uint64_t *relr = NULL;
    size_t relr_bytes = 0;
    size_t rela_count = 0;
    size_t rel_count = 0;

    for (; dynamic->tag != DT_NULL; ++dynamic) {
        const uint64_t value = dynamic->value;
        switch (dynamic->tag) {
        case DT_RELA:
            rela = (const struct RtldRela *)(base + value);
            break;
        case DT_RELAENT:
            if (value != sizeof(*rela))
                for (;;) {}
            break;
        case DT_RELENT:
            if (value != 16)
                for (;;) {}
            break;
        case DT_RELRSZ:
            relr_bytes = value;
            break;
        case DT_RELR:
            relr = (const uint64_t *)(base + value);
            break;
        case DT_RELRENT:
            if (value != sizeof(*relr))
                for (;;) {}
            break;
        case DT_RELACOUNT:
            rela_count = value;
            break;
        case DT_RELCOUNT:
            rel_count = value;
            break;
        }
    }

    for (size_t i = 0; i < rela_count; ++i) {
        while ((uint32_t)((const volatile struct RtldRela *)rela)[i].info != R_AARCH64_RELATIVE) {}
        *(uintptr_t *)(base + rela[i].offset) = base + rela[i].addend;
    }
    if (rel_count)
        for (;;) {}
    apply_relr(base, relr, relr_bytes);
}

void apply_module_relative_relocations(const struct RtldModule *module, RtldDiagnostic report) {
    for (size_t i = 0; i < module->relative_rel_count; ++i)
        report(rtld_fix_relative_rel_message);

    for (size_t i = 0; i < module->relative_rela_count; ++i) {
        const struct RtldRela *reloc = &module->rela[i];
        if ((uint32_t)reloc->info == R_AARCH64_RELATIVE)
            *(uintptr_t *)(module->base + reloc->offset) = module->base + reloc->addend;
    }

    const uint64_t *relr = NULL;
    size_t relr_bytes = 0;
    for (const struct RtldDyn *dyn = module->dynamic; dyn->tag != DT_NULL; ++dyn) {
        if (dyn->tag == DT_RELR)
            relr = (const uint64_t *)(module->base + dyn->value);
        else if (dyn->tag == DT_RELRSZ)
            relr_bytes = dyn->value;
    }
    apply_relr(module->base, relr, relr_bytes);
}
