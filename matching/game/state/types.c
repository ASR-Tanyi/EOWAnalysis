#include "../abi.h"

extern GAME_LOCAL const void *main_type_token;
extern GAME_LOCAL const void *root_type_token;
extern GAME_LOCAL const void *title_type_token;
extern GAME_LOCAL uint64_t main_type_guard;
extern GAME_LOCAL uint64_t root_type_guard;
extern GAME_LOCAL uint64_t title_type_guard;
extern GAME_LOCAL const unsigned char type_token_table[];
extern GAME_LOCAL const void *base_type_token;
extern GAME_LOCAL uint64_t base_type_guard;
extern GAME_LOCAL const unsigned char base_type_token_table[];

extern int __cxa_guard_acquire(uint64_t *);
extern void __cxa_guard_release(uint64_t *);

static inline __attribute__((always_inline)) const void *get_type_token(
        const void **token, uint64_t *guard, const void *table) {
    unsigned char initialized = __atomic_load_n((const unsigned char *)guard, __ATOMIC_ACQUIRE);
    if (__builtin_expect(!(initialized & 1), 0) &&
        __cxa_guard_acquire(guard)) {
        *token = table;
        __cxa_guard_release(guard);
    }
    return token;
}

const void *f_700165b580(void) {
    return get_type_token(&main_type_token, &main_type_guard, type_token_table);
}

const void *f_700169d1f4(void) {
    return get_type_token(&root_type_token, &root_type_guard, type_token_table);
}

const void *f_70016b89c8(void) {
    return get_type_token(&title_type_token, &title_type_guard, type_token_table);
}

static inline __attribute__((always_inline)) _Bool matches_type(
        const void *supplied, const void **token, uint64_t *guard) {
    return supplied == get_type_token(token, guard, type_token_table) ||
           supplied == get_type_token(&base_type_token, &base_type_guard, base_type_token_table);
}

_Bool f_700165b4a8(const void *self, const void *supplied) {
    (void)self;
    return matches_type(supplied, &main_type_token, &main_type_guard);
}

_Bool f_700169d11c(const void *self, const void *supplied) {
    (void)self;
    return matches_type(supplied, &root_type_token, &root_type_guard);
}

_Bool f_70016b88f0(const void *self, const void *supplied) {
    (void)self;
    return matches_type(supplied, &title_type_token, &title_type_guard);
}
