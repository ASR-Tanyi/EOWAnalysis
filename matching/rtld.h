#ifndef EOW_MATCHING_RTLD_H
#define EOW_MATCHING_RTLD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define RTLD_LOCAL __attribute__((visibility("hidden")))

typedef void (*RtldCallback)(void);
typedef void (*RtldDiagnostic)(const char *);

struct RtldDyn {
    int64_t tag;
    uint64_t value;
};

struct RtldRela {
    uint64_t offset;
    uint64_t info;
    int64_t addend;
};

struct RtldSym {
    uint32_t name;
    uint8_t info;
    uint8_t other;
    uint16_t section;
    uint64_t value;
    uint64_t size;
};

struct RtldModule {
    struct RtldModule *prev;
    struct RtldModule *next;
    const void *plt_relocs;
    const struct RtldRela *rela;
    const void *auxiliary;
    uintptr_t base;
    const struct RtldDyn *dynamic;
    size_t plt_reloc_bytes;
    RtldCallback init;
    RtldCallback fini;
    const void *hash_words;
    uintptr_t chain_or_bloom_words;
    const char *strings;
    const struct RtldSym *symbols;
    size_t string_bytes;
    uintptr_t *plt_got;
    size_t rela_bytes;
    size_t rel_bytes;
    size_t relative_rel_count;
    size_t relative_rela_count;
    size_t chain_count_or_gnu_shift;
    uintptr_t bucket_count_or_gnu_header;
    size_t soname_offset;
    size_t image_size;
    uint8_t plt_state;
    uint8_t unknown_c1[2];
    uint8_t flags;
    uint32_t unknown_c4;
    uintptr_t default_plt_target;
};

_Static_assert(sizeof(struct RtldModule) == 0xd0, "module record size");
_Static_assert(offsetof(struct RtldModule, dynamic) == 0x30, "dynamic table");
_Static_assert(offsetof(struct RtldModule, init) == 0x40, "init callback");
_Static_assert(offsetof(struct RtldModule, fini) == 0x48, "fini callback");
_Static_assert(offsetof(struct RtldModule, relative_rel_count) == 0x90, "REL count");
_Static_assert(offsetof(struct RtldModule, relative_rela_count) == 0x98, "RELA count");
_Static_assert(offsetof(struct RtldModule, flags) == 0xc3, "module flags");

struct RtldMemoryInfo {
    uintptr_t address;
    size_t size;
    uint32_t type;
    uint32_t attributes;
    uint32_t permissions;
    uint32_t device_refcount;
    uint32_t ipc_refcount;
    uint32_t padding;
};

struct StartupMemoryInfo {
    uint64_t total;
    uint64_t used;
    uint64_t fields[4];
    uint32_t last;
};

struct RtldMod0 {
    uint32_t magic;
    uint32_t dynamic_offset;
    uint32_t bss_start;
    uint32_t bss_end;
    uint32_t unwind_start;
    uint32_t unwind_end;
    uint32_t module_offset;
};

struct RtldModuleMetadata {
    uint32_t words[3];
    uint32_t has_extended_header;
};

RTLD_LOCAL extern struct RtldModule rtld_auto_modules;
RTLD_LOCAL extern uint32_t rtld_loader_ready;

void *fill_bytes(void *dest, int fill, size_t size);
void *move_bytes(void *dest, const void *src, size_t size);
void *branch_to_move_bytes(void *dest, const void *src, size_t size);
size_t c_string_length(const char *str);
int compare_c_strings(const char *a, const char *b);

void apply_loader_self_relocations(uintptr_t base, const struct RtldDyn *dynamic);
void apply_module_relative_relocations(const struct RtldModule *module, RtldDiagnostic report);
void initialize_module_loader(uintptr_t base, const struct RtldDyn *dynamic);
bool find_module_header(const struct RtldMod0 **out, struct RtldModuleMetadata *metadata, uintptr_t text);
bool module_rodata_has_offset_word(const uint32_t *header);
const struct RtldSym *lookup_module_symbol(const struct RtldModule *module, const char *name);
uintptr_t lookup_global_symbol(const char *name);

static inline uintptr_t lookup_auto_module_symbol(const char *name) {
    struct RtldModule *head = &rtld_auto_modules;
    for (struct RtldModule *module = head->next; module != head; module = module->next) {
        const struct RtldSym *sym = lookup_module_symbol(module, name);
        if (sym && sym->info >= 0x10)
            return module->base + sym->value;
    }
    return 0;
}

RTLD_LOCAL void set_loader_ready_flag(void);
RTLD_LOCAL void run_module_init_callbacks(void);
RTLD_LOCAL void run_module_fini_callbacks(void);
RtldCallback get_early_sdk_callback(void);
RtldCallback get_module_init_callback(void);
RtldCallback get_module_fini_callback(void);

uint32_t svc_query_memory(struct RtldMemoryInfo *info, uint32_t *page_info, uintptr_t address);
void svc_break(uint32_t reason, uintptr_t address, size_t size);
void svc_output_debug_string(const char *text, size_t size);
void report_loader_failure(const char *message);

#endif
