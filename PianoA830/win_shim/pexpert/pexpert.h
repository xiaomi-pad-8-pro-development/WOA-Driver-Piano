#pragma once
#include <stdbool.h>
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
bool PE_parse_boot_argn(const char *arg_string, void *arg_ptr, int max_len);
#ifdef __cplusplus
}
#endif
