#pragma once
#include <stdint.h>
#define PAGE_SIZE 4096
#define PAGE_SHIFT 12
#define page_size 4096ULL
typedef uintptr_t vm_offset_t;
typedef uint32_t ppnum_t;
extern uint64_t max_mem;
