#pragma once
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <IOKit/IOReturn.h>
#ifndef TRUE
#define TRUE 1
#endif
#ifndef FALSE
#define FALSE 0
#endif
typedef unsigned int IOOptionBits;
typedef size_t IOByteCount;
typedef uint64_t addr64_t;
typedef uint64_t IOVirtualAddress;
typedef uint64_t IOPhysicalAddress;
typedef unsigned int IODirection;
typedef void *task_t;
typedef int boolean_t;
#define TASK_NULL nullptr
typedef uint32_t AbsoluteTime;
enum {
    kIODirectionNone = 0,
    kIODirectionIn = 1,
    kIODirectionOut = 2,
    kIODirectionInOut = 3,
    kIOMemoryMapperNone = 0x800,
    kIOMemoryPhysicallyContiguous = 0x10,
    kIOMemoryPersistent = 0x10000,
    kIOMemoryPageable = 0x100000,
    kIOMemoryKernelUserShared = 0x200000,
    kIOMapAnywhere = 0x1,
    kIOMapInhibitCache = 0x100,
    kIOMapWriteCombineCache = 0x200,
    kIOMapCopybackCache = 0x400,
    kIOMapReadOnly = 0x800,
};
#ifdef __cplusplus
extern "C" {
#endif
extern task_t kernel_task;
#ifdef __cplusplus
}
#endif
