#include "../include/rtld.h"

#include <elf.h>

#define MOD0_MAGIC UINT32_C(0x30444f4d)

enum {
    CODE_STATIC = 3,
    CODE_PROCESS = 8,
    PERMISSION_READ = 1,
    PERMISSION_EXECUTE = 4,
    PLT_USES_RELA = 2,
    BIND_NOW = 4,
    UNRESOLVED_RELOCATION = 8,
    USES_GNU_HASH = 16,
};

typedef uintptr_t (*ManualLookup)(struct RtldModule *, const char *);

STARTUP_LOCAL extern struct RtldModule *rtld_self_record_slot;
STARTUP_LOCAL extern const struct RtldMod0 *rtld_mod0_slot;
STARTUP_LOCAL extern struct RtldModule rtld_manual_modules;
STARTUP_LOCAL extern uint8_t rtld_debug_flag;
STARTUP_LOCAL extern ManualLookup rtld_manual_lookup;
extern void resolve_plt_trampoline(void);

bool module_rodata_has_offset_word(const uint32_t *header) {
    uint32_t word = *header;
    return word != 0 && word != 0xea000000 && word != 0x14000002;
}

static bool is_code(const struct HorizonMemoryInfo *info) {
    return info->type == CODE_STATIC || info->type == CODE_PROCESS;
}

bool find_module_header(const struct RtldMod0 **out, struct RtldModuleMetadata *metadata, uintptr_t text) {
    *out = NULL;
    *metadata = (struct RtldModuleMetadata){0};
    struct HorizonMemoryInfo info = {0};
    uint32_t page_info = 0;
    if (svc_query_memory(&info, &page_info, text) != 0 || !is_code(&info) || info.address != text
            || (info.permissions != PERMISSION_READ && !(info.permissions & PERMISSION_EXECUTE)))
        return false;

    uintptr_t mod0;
    uintptr_t metadata_address = 0;
    bool has_offset = false;
    if (info.permissions & PERMISSION_READ) {
        const uint32_t *header = (const uint32_t *)text;
        mod0 = text + header[1];
        if (header[0] != 0 && header[0] != 0xea000000 && header[0] != 0x14000002) {
            has_offset = true;
            metadata_address = text + header[2];
        }
    } else {
        uintptr_t rodata;
        do {
            rodata = info.address + info.size;
            if (svc_query_memory(&info, &page_info, rodata) != 0)
                return false;
        } while (info.permissions & PERMISSION_EXECUTE);
        if (!is_code(&info) || info.permissions != PERMISSION_READ)
            return false;
        const uint32_t *header = (const uint32_t *)rodata;
        has_offset = module_rodata_has_offset_word(header);
        mod0 = rodata + header[1];
        metadata_address = rodata + header[2];
    }

    struct RtldModuleMetadata parsed = {0};
    if (metadata_address)
        branch_to_move_bytes(parsed.words, (const void *)metadata_address, sizeof(parsed.words));
    parsed.has_extended_header = has_offset && (int32_t)parsed.words[0] > 18;
    if (parsed.words[0] >= 18 && ((mod0 | metadata_address) & 3))
        return false;
    const struct RtldMod0 *header = (const struct RtldMod0 *)mod0;
    if (header->magic != MOD0_MAGIC)
        return false;
    *out = header;
    *metadata = parsed;
    return true;
}

static inline __attribute__((always_inline))
void read_module_dynamic(struct RtldModule *module, uintptr_t base,
                         const struct RtldDyn *dynamic, size_t image_size) {
    module->prev = module;
    module->next = module;
    module->base = base;
    module->dynamic = dynamic;
    module->image_size = image_size;
    module->plt_relocs = NULL;
    module->rela = NULL;
    module->auxiliary = NULL;
    module->plt_reloc_bytes = 0;
    module->init = NULL;
    module->fini = NULL;
    fill_bytes((unsigned char *)module + offsetof(struct RtldModule, hash_words), 0, 16);
    module->strings = NULL;
    module->symbols = NULL;
    module->string_bytes = 0;
    module->plt_got = NULL;
    module->rela_bytes = 0;
    module->rel_bytes = 0;
    module->relative_rel_count = 0;
    module->relative_rela_count = 0;
    fill_bytes((unsigned char *)module + offsetof(struct RtldModule, chain_count_or_gnu_shift), 0, 16);
    module->soname_offset = 0;
    module->plt_state = 0x14;
    module->flags = 0;
    module->default_plt_target = 0;

    const uint32_t *sysv = NULL;
    const uint32_t *gnu = NULL;
    for (const struct RtldDyn *tag = dynamic; tag->tag; ++tag) {
        uint64_t value = tag->value;
        switch (tag->tag) {
        case DT_PLTRELSZ: module->plt_reloc_bytes = value; break;
        case DT_PLTGOT: module->plt_got = (uintptr_t *)(base + value); break;
        case DT_HASH: sysv = (const uint32_t *)(base + value); break;
        case DT_STRTAB: module->strings = (const char *)(base + value); break;
        case DT_SYMTAB: module->symbols = (const struct RtldSym *)(base + value); break;
        case DT_RELA:
        case DT_REL: module->rela = (const struct RtldRela *)(base + value); break;
        case DT_RELASZ: module->rela_bytes = value; break;
        case DT_RELAENT:
        case DT_SYMENT:
            if (value != sizeof(Elf64_Rela)) svc_break(0, 0, 0);
            break;
        case DT_STRSZ: module->string_bytes = value; break;
        case DT_INIT: module->init = (StartupCallback)(base + value); break;
        case DT_FINI: module->fini = (StartupCallback)(base + value); break;
        case DT_SONAME: module->soname_offset = value; break;
        case DT_RELSZ: module->rel_bytes = value; break;
        case DT_RELENT:
            if (value != sizeof(Elf64_Rel)) svc_break(0, 0, 0);
            break;
        case DT_PLTREL:
            module->flags = (module->flags & ~PLT_USES_RELA) | (value == DT_RELA ? PLT_USES_RELA : 0);
            if (value != DT_RELA && value != DT_REL) svc_break(0, 0, 0);
            break;
        case DT_JMPREL: module->plt_relocs = (const void *)(base + value); break;
        case DT_BIND_NOW: module->flags |= BIND_NOW; break;
        case DT_FLAGS:
            if (value & DF_BIND_NOW) module->flags |= BIND_NOW;
            break;
        case DT_RELRENT:
            if (value != sizeof(uint64_t)) svc_break(0, 0, 0);
            break;
        case DT_GNU_HASH: gnu = (const uint32_t *)(base + value); break;
        case DT_RELACOUNT: module->relative_rela_count = value; break;
        case DT_RELCOUNT: module->relative_rel_count = value; break;
        case DT_FLAGS_1:
            if (value & DF_1_NOW) module->flags |= BIND_NOW;
            break;
        }
    }
    if (gnu) {
        module->flags |= USES_GNU_HASH;
        module->hash_words = gnu + 4;
        module->chain_or_bloom_words = gnu[2];
        module->chain_count_or_gnu_shift = gnu[3];
        module->bucket_count_or_gnu_header = (uintptr_t)gnu;
    } else if (sysv) {
        module->hash_words = sysv + 2;
        module->chain_or_bloom_words = (uintptr_t)(sysv + 2 + sysv[0]);
        module->chain_count_or_gnu_shift = sysv[1];
        module->bucket_count_or_gnu_header = sysv[0];
    }
}

static void append_module(struct RtldModule *head, struct RtldModule *record) {
    record->prev = head->prev;
    record->next = head;
    head->prev->next = record;
    head->prev = record;
}

static size_t module_size(uintptr_t base, const struct RtldMod0 *mod0) {
    return (((uintptr_t)mod0 + mod0->bss_end + 0xfff) & ~(uintptr_t)0xfff) - base;
}

static void publish_loader_symbol(struct RtldModule *module, const char *name, uintptr_t address) {
    const struct RtldSym *sym = lookup_module_symbol(module, name);
    if (sym && sym->info >= 0x10)
        *(uintptr_t *)(module->base + sym->value) = address;
}

static inline uintptr_t resolve_symbol(struct RtldModule *module, const struct RtldSym *sym,
                                       ManualLookup manual, bool *used_manual) {
    const char *name = module->strings + sym->name;
    if (sym->other & 3) {
        const struct RtldSym *local = lookup_module_symbol(module, name);
        return local ? module->base + local->value : 0;
    }
    uintptr_t address = lookup_auto_module_symbol(name);
    if (!address && manual) {
        *used_manual = true;
        address = manual(module, name);
    }
    return address;
}

static void unresolved_warning(const struct RtldModule *module, const struct RtldSym *sym, const char *prefix) {
    const char *const suffix = "'\n";
    const char *name = module->strings + sym->name;
    svc_output_debug_string(prefix, c_string_length(prefix));
    svc_output_debug_string(name, c_string_length(name));
    svc_output_debug_string(suffix, c_string_length(suffix));
}

uintptr_t resolve_plt_jump_slot(struct RtldModule *module, uint32_t index) {
    if (!(module->flags & PLT_USES_RELA)) {
        report_loader_failure("RoModule::BindJumpSlotRel is called");
        return 0;
    }
    const struct RtldRela *reloc = (const struct RtldRela *)module->plt_relocs + index;
    const struct RtldSym *sym = &module->symbols[ELF64_R_SYM(reloc->info)];
    bool used_manual = false;
    uintptr_t target = resolve_symbol(module, sym, rtld_manual_lookup, &used_manual);
    if (target)
        target += reloc->addend;
    else if (ELF64_ST_BIND(sym->info) != STB_WEAK)
        unresolved_warning(module, sym, "[rtld] Unresolved symbol: '");
    *(uintptr_t *)(module->base + reloc->offset) = target;
    return target;
}

static inline __attribute__((always_inline))
void relocate_symbols(struct RtldModule *module) {
    bool debug = rtld_debug_flag != 0;
    ManualLookup manual = rtld_manual_lookup;
    bool bind_now = (module->flags & BIND_NOW) != 0;
    for (size_t i = module->relative_rel_count; i < module->rel_bytes / 16; ++i)
        report_loader_failure("RoModule::RelocateRel is called");

    for (size_t i = module->relative_rela_count; i < module->rela_bytes / sizeof(struct RtldRela); ++i) {
        const struct RtldRela *reloc = &module->rela[i];
        switch ((uint32_t)reloc->info) {
        case R_AARCH64_COPY:
            report_loader_failure("R_COPY is not supported");
            break;
        case R_AARCH64_ABS64:
        case R_AARCH64_ABS32:
        case R_AARCH64_GLOB_DAT: {
            const struct RtldSym *sym = &module->symbols[ELF64_R_SYM(reloc->info)];
            bool used_manual = false;
            uintptr_t address = resolve_symbol(module, sym, manual, &used_manual);
            if (address || ELF64_ST_BIND(sym->info) == STB_WEAK) {
                *(uintptr_t *)(module->base + reloc->offset) = address + reloc->addend;
                if (!address || (used_manual && address - module->base >= module->image_size))
                    module->flags |= UNRESOLVED_RELOCATION;
            } else {
                module->flags |= UNRESOLVED_RELOCATION;
                if (debug)
                    unresolved_warning(module, sym, "[ro] warning: unresolved symbol = '");
            }
            break;
        }
        }
    }

    if (!(module->flags & PLT_USES_RELA)) {
        for (size_t i = 0; i < module->plt_reloc_bytes / 16; ++i)
            report_loader_failure("RoModule::RelocatePltRel is called");
    } else {
        const struct RtldRela *entries = module->plt_relocs;
        for (size_t i = 0; i < module->plt_reloc_bytes / sizeof(*entries); ++i) {
            const struct RtldRela *reloc = &entries[i];
            if (ELF64_R_TYPE(reloc->info) != R_AARCH64_JUMP_SLOT)
                continue;
            uintptr_t *slot = (uintptr_t *)(module->base + reloc->offset);
            uintptr_t target = *slot + module->base;
            if (module->default_plt_target) {
                if (module->default_plt_target != target)
                    report_loader_failure("m_ArchData.defaultPltGot != *pTarget + m_Base");
            } else {
                module->default_plt_target = target;
            }
            if (bind_now) {
                const struct RtldSym *sym = &module->symbols[ELF64_R_SYM(reloc->info)];
                bool used_manual = false;
                uintptr_t address = resolve_symbol(module, sym, manual, &used_manual);
                if (address || ELF64_ST_BIND(sym->info) == STB_WEAK)
                    target = address + reloc->addend;
                else if (debug)
                    unresolved_warning(module, sym, "[ro] warning: unresolved symbol = '");
            }
            *slot = target;
        }
    }
    if (module->plt_got) {
        module->plt_got[1] = (uintptr_t)module;
        module->plt_got[2] = (uintptr_t)resolve_plt_trampoline;
    }
}

void initialize_module_loader(uintptr_t base, const struct RtldDyn *dynamic) {
    struct RtldModule *head = &rtld_auto_modules;
    struct RtldModule *self = rtld_self_record_slot;
    *self = (struct RtldModule){0};
    head->prev = head->next = head;
    rtld_manual_modules.prev = rtld_manual_modules.next = &rtld_manual_modules;

    const struct RtldMod0 *mod0 = rtld_mod0_slot;
    while (((const volatile struct RtldMod0 *)mod0)->magic != MOD0_MAGIC) {}
    read_module_dynamic(self, base, dynamic, module_size(base, mod0));
    append_module(head, self);

    uintptr_t cursor = 0;
    for (;;) {
        struct HorizonMemoryInfo info = {0};
        uint32_t page_info = 0;
        if (svc_query_memory(&info, &page_info, cursor) != 0)
            for (;;) {}
        if ((info.permissions & PERMISSION_EXECUTE) && info.type == CODE_STATIC && info.address != base) {
            struct RtldModuleMetadata metadata;
            if (!find_module_header(&mod0, &metadata, info.address))
                for (;;) {}

            if (mod0->bss_end != mod0->bss_start)
                fill_bytes((void *)((uintptr_t)mod0 + mod0->bss_start), 0, mod0->bss_end - mod0->bss_start);
            size_t size = module_size(info.address, mod0);
            while (((volatile struct HorizonMemoryInfo *)&info)->size > size) {}
            struct RtldModule *module = (struct RtldModule *)((uintptr_t)mod0 + mod0->module_offset);
            const struct RtldDyn *tags = (const struct RtldDyn *)((uintptr_t)mod0 + mod0->dynamic_offset);
            read_module_dynamic(module, info.address, tags, size);
            apply_module_relative_relocations(module, report_loader_failure);
            append_module(head, module);
        }
        uintptr_t next = info.address + info.size;
        if (next <= cursor)
            break;
        cursor = next;
    }

    for (struct RtldModule *module = head->next; module != head; module = module->next) {
        publish_loader_symbol(module, "_ZN2nn2ro6detail15g_pAutoLoadListE", (uintptr_t)head);
        publish_loader_symbol(module, "_ZN2nn2ro6detail17g_pManualLoadListE", (uintptr_t)&rtld_manual_modules);
        publish_loader_symbol(module, "_ZN2nn2ro6detail14g_pRoDebugFlagE", (uintptr_t)&rtld_debug_flag);
        publish_loader_symbol(module, "_ZN2nn2ro6detail34g_pLookupGlobalAutoFunctionPointerE", (uintptr_t)lookup_global_symbol);
        publish_loader_symbol(module, "_ZN2nn2ro6detail36g_pLookupGlobalManualFunctionPointerE", (uintptr_t)&rtld_manual_lookup);
    }
    for (struct RtldModule *module = head->next; module != head; module = module->next)
        relocate_symbols(module);
}
