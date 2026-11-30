#pragma once
#include <IOKit/IOTypes.h>
typedef struct _IOLock IOLock;
typedef struct _IORecursiveLock IORecursiveLock;
typedef struct _IOSimpleLock IOSimpleLock;
typedef uintptr_t IOInterruptState;
#ifdef __cplusplus
extern "C" {
#endif
IOLock *IOLockAlloc(void);
void IOLockFree(IOLock *lock);
void IOLockLock(IOLock *lock);
int IOLockTryLock(IOLock *lock);
void IOLockUnlock(IOLock *lock);
int IOLockSleep(IOLock *lock, void *event, int interType);
int IOLockSleepDeadline(IOLock *lock, void *event, uint64_t deadline, int interType);
void IOLockWakeup(IOLock *lock, void *event, bool oneThread);
IORecursiveLock *IORecursiveLockAlloc(void);
void IORecursiveLockFree(IORecursiveLock *lock);
void IORecursiveLockLock(IORecursiveLock *lock);
void IORecursiveLockUnlock(IORecursiveLock *lock);
IOSimpleLock *IOSimpleLockAlloc(void);
void IOSimpleLockFree(IOSimpleLock *lock);
IOInterruptState IOSimpleLockLockDisableInterrupt(IOSimpleLock *lock);
void IOSimpleLockUnlockEnableInterrupt(IOSimpleLock *lock, IOInterruptState state);
#ifdef __cplusplus
}
#endif
#define THREAD_UNINT 0
