#include "../include/rtld.h"

void report_loader_failure(const char *message) {
    svc_output_debug_string(message, c_string_length(message));
    svc_break(0, 0, 0);
}
