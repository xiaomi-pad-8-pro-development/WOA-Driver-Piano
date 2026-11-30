#pragma once
#include <IOKit/IOTypes.h>
#include <IOKit/IOLocks.h>
#include <string.h>
#include <stdio.h>
#ifdef __cplusplus
extern "C" {
#endif
void IOLog(const char *fmt, ...);
void IODelay(uint32_t microseconds);
void IOSleep(uint32_t milliseconds);
void *IOMalloc(size_t size);
void *IOMallocZero(size_t size);
void IOFree(void *address, size_t size);
void *IOMallocData(size_t size);
void IOFreeData(void *address, size_t size);
void *kalloc_data(size_t size, int flags);
void kfree_data(void *address, size_t size);
void bzero_phys(uint64_t phys, uint32_t bytes);
#ifdef __cplusplus
}
#endif
#define IONew(type, count) ((type *)IOMallocZero(sizeof(type) * (size_t)(count)))
#define IODelete(ptr, type, count) do { if (ptr) IOFree((void *)(ptr), sizeof(type) * (size_t)(count)); } while (0)
#define IONewData(type, count) IONew(type, count)
#define IODeleteData(ptr, type, count) do { if (ptr) IOFree((void *)(ptr), sizeof(type) * (size_t)(count)); } while (0)
#define IONewDataShareable(type, count) IONewData(type, count)
#define IODeleteDataShareable(ptr, type, count) IODeleteData(ptr, type, count)
#define OSMalloc(size, tag) IOMallocZero(size)
#define OSFree(ptr, size, tag) IOFree(ptr, size)
#define OSSafeReleaseNULL(p) do { if (p) { (p)->release(); (p) = nullptr; } } while (0)
