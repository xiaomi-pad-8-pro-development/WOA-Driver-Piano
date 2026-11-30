#pragma once
#include <stdint.h>
typedef void *vm_map_t;
#define kernel_map ((vm_map_t)1)
static inline uint64_t vm_map_page_size(vm_map_t m) { (void)m; return 4096ULL; }
enum { VM_WIMG_MASK = 0x7, VM_WIMG_WCOMB = 1, VM_WIMG_USE_DEFAULT = 0 };
