#include "../abi.h"

extern GAME_LOCAL const char vector_diagnostic_name[];
extern _Noreturn void f_70003358f0(const char *);
extern _Noreturn void f_700036c390(const char *);

_Noreturn void f_700235ef7c(void) {
    f_70003358f0(vector_diagnostic_name);
}

_Noreturn void f_700235ff08(void) {
    f_700036c390(vector_diagnostic_name);
}

_Noreturn void f_700275c0a8(void) {
    f_700036c390(vector_diagnostic_name);
}
