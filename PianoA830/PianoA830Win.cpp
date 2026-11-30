/* SPDX-License-Identifier: MIT */
#include <IOKit/IOTypes.h>
#include <IOKit/IOReturn.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <IOKit/IOMultiMemoryDescriptor.h>
#include <IOKit/IODeviceMemory.h>
#include <kern/clock.h>
#include <kern/sched_prim.h>
#include <kern/thread.h>
#include <kern/thread_call.h>
#include <mach/vm_param.h>
#include <mach/kmod.h>
#include <pexpert/pexpert.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "Adreno830Board.h"
#include "Adreno830Device.h"
#include "Adreno830Status.h"
#include "NativeAdrenoABI.h"
#include "NativeAdrenoPublish.h"
#include "NativeAdrenoUserClient.h"
#include "NativeAdrenoMemory.h"
#include "NativeAdrenoRing.h"
#include "NativeAdrenoSubmit.h"
#include "NativeAdrenoStatus.h"
#include "NativeAdrenoTimer.h"
#include "NativeAdrenoVm.h"
#include "Sm8750SocInfo.h"
#include "PianoGpuInputs.h"

/* ---- Windows Kernel Definitions ---- */
extern "C" {
typedef long NTSTATUS;
typedef unsigned long ULONG;
typedef unsigned short USHORT;
typedef unsigned char UCHAR;
typedef unsigned long long ULONGLONG;
typedef long long LONGLONG;
typedef void *PVOID;
typedef void *HANDLE;
typedef const wchar_t *PCWSTR;
typedef wchar_t WCHAR;
typedef struct _UNICODE_STRING { USHORT Length, MaximumLength; WCHAR *Buffer; } UNICODE_STRING, *PUNICODE_STRING;
typedef struct _OBJECT_ATTRIBUTES {
    ULONG Length; HANDLE RootDirectory; PUNICODE_STRING ObjectName;
    ULONG Attributes; PVOID SecurityDescriptor; PVOID SecurityQualityOfService;
} OBJECT_ATTRIBUTES, *POBJECT_ATTRIBUTES;
typedef struct _IO_STATUS_BLOCK { union { NTSTATUS Status; PVOID Pointer; }; uintptr_t Information; } IO_STATUS_BLOCK, *PIO_STATUS_BLOCK;
typedef union _LARGE_INTEGER { LONGLONG QuadPart; } LARGE_INTEGER, *PLARGE_INTEGER;
typedef LARGE_INTEGER PHYSICAL_ADDRESS;

#define NTAPI __stdcall
#define STATUS_SUCCESS ((NTSTATUS)0)
#define STATUS_UNSUCCESSFUL ((NTSTATUS)0xC0000001L)
#define STATUS_INVALID_PARAMETER ((NTSTATUS)0xC000000DL)
#define STATUS_INVALID_DEVICE_REQUEST ((NTSTATUS)0xC0000010L)
#define STATUS_INSUFFICIENT_RESOURCES ((NTSTATUS)0xC000009AL)
#define OBJ_CASE_INSENSITIVE 0x40L
#define OBJ_KERNEL_HANDLE 0x200L
#define GENERIC_WRITE 0x40000000L
#define SYNCHRONIZE 0x00100000L
#define FILE_SHARE_READ 1
#define FILE_SYNCHRONOUS_IO_NONALERT 0x20
#define FILE_DEVICE_UNKNOWN 0x22
#define IRP_MJ_CREATE 0x00
#define IRP_MJ_CLOSE 0x02
#define IRP_MJ_DEVICE_CONTROL 0x0E
#define IRP_MJ_MAXIMUM_FUNCTION 0x1B

typedef struct _MDL {
    struct _MDL *Next;
    short Size;
    short MdlFlags;
    void *Process;
    PVOID MappedSystemVa;
    PVOID StartVa;
    ULONG ByteCount;
    ULONG ByteOffset;
} MDL, *PMDL;

typedef struct _KMUTEX { uint64_t opaque[8]; } KMUTEX, *PKMUTEX;
typedef struct _KEVENT { uint64_t opaque[4]; } KEVENT, *PKEVENT;
typedef uintptr_t KSPIN_LOCK, *PKSPIN_LOCK;
typedef UCHAR KIRQL;

typedef struct _DRIVER_OBJECT DRIVER_OBJECT, *PDRIVER_OBJECT;
typedef struct _DEVICE_OBJECT DEVICE_OBJECT, *PDEVICE_OBJECT;
typedef struct _FILE_OBJECT {
    short Type, Size;
    PDEVICE_OBJECT DeviceObject;
    PVOID Vpb;
    PVOID FsContext;
    PVOID FsContext2;
} FILE_OBJECT, *PFILE_OBJECT;

typedef struct _IO_STACK_LOCATION {
    UCHAR MajorFunction;
    UCHAR MinorFunction;
    UCHAR Flags;
    UCHAR Control;
    union {
        struct {
            ULONG OutputBufferLength;
            ULONG Pad0;
            ULONG InputBufferLength;
            ULONG Pad1;
            ULONG IoControlCode;
            ULONG Pad2;
            PVOID Type3InputBuffer;
        } DeviceIoControl;
        struct { ULONG Dummy[8]; } Raw;
    } Parameters;
    PDEVICE_OBJECT DeviceObject;
    PFILE_OBJECT FileObject;
} IO_STACK_LOCATION, *PIO_STACK_LOCATION;

typedef struct _IRP {
    short Type;
    USHORT Size;
    PMDL MdlAddress;
    ULONG Flags;
    union { struct _IRP *MasterIrp; PVOID SystemBuffer; } AssociatedIrp;
    uint64_t ThreadListEntry[2];
    IO_STATUS_BLOCK IoStatus;
    char RequestorMode;
    UCHAR PendingReturned;
    char StackCount;
    char CurrentLocation;
    UCHAR Cancel;
    KIRQL CancelIrql;
    char ApcEnvironment;
    UCHAR AllocationFlags;
    PIO_STATUS_BLOCK UserIosb;
    PKEVENT UserEvent;
    uint64_t Overlay[2];
    PVOID CancelRoutine;
    PVOID UserBuffer;
    union {
        struct {
            uint64_t DeviceQueueEntry[3];
            PVOID Thread;
            char *AuxiliaryBuffer;
            uint64_t ListEntry[2];
            PIO_STACK_LOCATION CurrentStackLocation;
        } Overlay;
    } Tail;
} IRP, *PIRP;

typedef NTSTATUS (*PDRIVER_DISPATCH)(PDEVICE_OBJECT, PIRP);
typedef void (*PDRIVER_UNLOAD)(PDRIVER_OBJECT);
struct _DRIVER_OBJECT {
    short Type, Size;
    PDEVICE_OBJECT DeviceObject;
    ULONG Flags;
    PVOID DriverStart;
    ULONG DriverSize;
    PVOID DriverSection;
    PVOID DriverExtension;
    UNICODE_STRING DriverName;
    PUNICODE_STRING HardwareDatabase;
    PVOID FastIoDispatch;
    PVOID DriverInit;
    PVOID DriverStartIo;
    PDRIVER_UNLOAD DriverUnload;
    PDRIVER_DISPATCH MajorFunction[IRP_MJ_MAXIMUM_FUNCTION + 1];
};
struct _DEVICE_OBJECT {
    short Type, Size;
    long ReferenceCount;
    PDRIVER_OBJECT DriverObject;
    PDEVICE_OBJECT NextDevice;
    PDEVICE_OBJECT AttachedDevice;
    PIRP CurrentIrp;
    PVOID Timer;
    ULONG Flags;
};

__declspec(dllimport) void NTAPI RtlInitUnicodeString(PUNICODE_STRING, PCWSTR);
__declspec(dllimport) NTSTATUS NTAPI IoCreateDevice(PDRIVER_OBJECT, ULONG, PUNICODE_STRING, ULONG, ULONG, UCHAR, PDEVICE_OBJECT *);
__declspec(dllimport) void NTAPI IoDeleteDevice(PDEVICE_OBJECT);
__declspec(dllimport) NTSTATUS NTAPI IoCreateSymbolicLink(PUNICODE_STRING, PUNICODE_STRING);
__declspec(dllimport) NTSTATUS NTAPI IoDeleteSymbolicLink(PUNICODE_STRING);
__declspec(dllimport) void NTAPI IofCompleteRequest(PIRP, char);
__declspec(dllimport) NTSTATUS NTAPI IoGetDeviceObjectPointer(PUNICODE_STRING, ULONG, PVOID *, PDEVICE_OBJECT *);
__declspec(dllimport) PIRP NTAPI IoBuildDeviceIoControlRequest(ULONG, PDEVICE_OBJECT, PVOID, ULONG, PVOID, ULONG, UCHAR, PKEVENT, PIO_STATUS_BLOCK);
__declspec(dllimport) NTSTATUS NTAPI IofCallDriver(PDEVICE_OBJECT, PIRP);
__declspec(dllimport) void NTAPI ObfDereferenceObject(PVOID);
__declspec(dllimport) PMDL NTAPI IoAllocateMdl(PVOID, ULONG, UCHAR, UCHAR, PIRP);
__declspec(dllimport) void NTAPI IoFreeMdl(PMDL);
__declspec(dllimport) PVOID NTAPI MmMapIoSpace(PHYSICAL_ADDRESS, size_t, int);
__declspec(dllimport) PVOID NTAPI MmMapIoSpaceEx(PHYSICAL_ADDRESS, size_t, ULONG);
__declspec(dllimport) void NTAPI MmUnmapIoSpace(PVOID, size_t);
__declspec(dllimport) PVOID NTAPI MmAllocateContiguousMemorySpecifyCache(size_t, PHYSICAL_ADDRESS, PHYSICAL_ADDRESS, PHYSICAL_ADDRESS, int);
__declspec(dllimport) void NTAPI MmFreeContiguousMemory(PVOID);
__declspec(dllimport) PMDL NTAPI MmAllocatePagesForMdlEx(PHYSICAL_ADDRESS, PHYSICAL_ADDRESS, PHYSICAL_ADDRESS, size_t, int, ULONG);
__declspec(dllimport) void NTAPI MmFreePagesFromMdl(PMDL);
__declspec(dllimport) PVOID NTAPI MmMapLockedPagesSpecifyCache(PMDL, char, int, PVOID, ULONG, ULONG);
__declspec(dllimport) void NTAPI MmUnmapLockedPages(PVOID, PMDL);
__declspec(dllimport) void NTAPI MmProbeAndLockPages(PMDL, char, int);
__declspec(dllimport) void NTAPI MmUnlockPages(PMDL);
__declspec(dllimport) void NTAPI MmBuildMdlForNonPagedPool(PMDL);
__declspec(dllimport) PHYSICAL_ADDRESS NTAPI MmGetPhysicalAddress(PVOID);
__declspec(dllimport) PVOID NTAPI ExAllocatePoolWithTag(ULONG, size_t, ULONG);
__declspec(dllimport) void NTAPI ExFreePoolWithTag(PVOID, ULONG);
__declspec(dllimport) NTSTATUS NTAPI PsCreateSystemThread(HANDLE *, ULONG, POBJECT_ATTRIBUTES, HANDLE, PVOID, void (*)(PVOID), PVOID);
__declspec(dllimport) NTSTATUS NTAPI PsTerminateSystemThread(NTSTATUS);
__declspec(dllimport) NTSTATUS NTAPI KeDelayExecutionThread(char, UCHAR, PLARGE_INTEGER);
__declspec(dllimport) LARGE_INTEGER NTAPI KeQueryPerformanceCounter(PLARGE_INTEGER);
__declspec(dllimport) void NTAPI KeInitializeMutex(PKMUTEX, ULONG);
__declspec(dllimport) NTSTATUS NTAPI KeWaitForSingleObject(PVOID, ULONG, char, UCHAR, PLARGE_INTEGER);
__declspec(dllimport) long NTAPI KeReleaseMutex(PKMUTEX, UCHAR);
__declspec(dllimport) void NTAPI KeInitializeEvent(PKEVENT, int, UCHAR);
__declspec(dllimport) long NTAPI KeSetEvent(PKEVENT, long, UCHAR);
__declspec(dllimport) void NTAPI KeClearEvent(PKEVENT);
__declspec(dllimport) void NTAPI KeInitializeSpinLock(PKSPIN_LOCK);
__declspec(dllimport) KIRQL NTAPI KeAcquireSpinLockRaiseToDpc(PKSPIN_LOCK);
__declspec(dllimport) void NTAPI KeReleaseSpinLock(PKSPIN_LOCK, KIRQL);
__declspec(dllimport) NTSTATUS NTAPI ZwCreateFile(HANDLE *, ULONG, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK, PLARGE_INTEGER, ULONG, ULONG, ULONG, ULONG, PVOID, ULONG);
__declspec(dllimport) NTSTATUS NTAPI ZwWriteFile(HANDLE, HANDLE, PVOID, PVOID, PIO_STATUS_BLOCK, PVOID, ULONG, PLARGE_INTEGER, ULONG *);
__declspec(dllimport) NTSTATUS NTAPI ZwOpenSection(HANDLE *, ULONG, POBJECT_ATTRIBUTES);
__declspec(dllimport) NTSTATUS NTAPI ZwMapViewOfSection(HANDLE, HANDLE, PVOID *, uintptr_t, size_t, PLARGE_INTEGER, size_t *, ULONG, ULONG, ULONG);
__declspec(dllimport) NTSTATUS NTAPI ZwUnmapViewOfSection(HANDLE, PVOID);
__declspec(dllimport) NTSTATUS NTAPI ZwFlushBuffersFile(HANDLE, PIO_STATUS_BLOCK);
__declspec(dllimport) NTSTATUS NTAPI ZwClose(HANDLE);
}

/* ---- C++ placement / kernel global new/delete ---- */
void *operator new(size_t n) {
    void *p = ExAllocatePoolWithTag(0, n ? n : 1, '830A');
    if (p && n) memset(p, 0, n);
    return p;
}
void *operator new[](size_t n) { return ::operator new(n); }
void operator delete(void *p) noexcept { if (p) ExFreePoolWithTag(p, '830A'); }
void operator delete(void *p, size_t) noexcept { if (p) ExFreePoolWithTag(p, '830A'); }
void operator delete[](void *p) noexcept { if (p) ExFreePoolWithTag(p, '830A'); }
void operator delete[](void *p, size_t) noexcept { if (p) ExFreePoolWithTag(p, '830A'); }

/* ---- Firmware images from PianoGpuFw.S ---- */
extern "C" {
extern const uint8_t native_adreno_firmware_image[];
extern const uint8_t native_adreno_sqe_firmware_image[];
extern const uint8_t native_adreno_aqe_firmware_image[];
extern const uint8_t native_adreno_zap_image[];
extern const uint64_t native_adreno_firmware_image_size;
extern const uint64_t native_adreno_sqe_firmware_image_size;
extern const uint64_t native_adreno_aqe_firmware_image_size;
extern const uint64_t native_adreno_zap_image_size;

task_t kernel_task = (task_t)1;
kmod_info_t g_kernel_kmod_info = { "PianoA830" };
}
uint64_t max_mem = 8ULL << 30;

/* ---- klibc extras ---- */
extern "C" {
volatile uint32_t adreno830_profile_value = 1 /* A830ProfileAnnibale */;
uint64_t gPhysBase = 0x0ULL;
uint64_t gPhysSize = 0x10000000000ULL;
void *memcpy(void *dst, const void *src, size_t n) {
    uint8_t *d = (uint8_t *)dst; const uint8_t *s = (const uint8_t *)src;
    for (size_t i = 0; i < n; ++i) d[i] = s[i];
    return dst;
}
void *memset(void *dst, int c, size_t n) {
    uint8_t *d = (uint8_t *)dst;
    for (size_t i = 0; i < n; ++i) d[i] = (uint8_t)c;
    return dst;
}
int memcmp(const void *a, const void *b, size_t n) {
    const uint8_t *x = (const uint8_t *)a, *y = (const uint8_t *)b;
    for (size_t i = 0; i < n; ++i) if (x[i] != y[i]) return (int)x[i] - (int)y[i];
    return 0;
}
size_t strnlen(const char *s, size_t maxlen) {
    size_t i = 0; while (i < maxlen && s[i]) ++i; return i;
}
size_t strlcpy(char *dst, const char *src, size_t size) {
    size_t slen = strlen(src);
    if (size) {
        size_t cp = slen < size - 1 ? slen : size - 1;
        memcpy(dst, src, cp);
        dst[cp] = '\0';
    }
    return slen;
}
void bzero(void *s, size_t n) { memset(s, 0, n); }
}

/* ---- Log buffer (64 KiB -> C:\PianoA830.log) ---- */
static char g_log[65536];
static size_t g_log_pos = 0;
static KSPIN_LOCK g_log_lock;
static bool g_log_lock_init = false;

static void log_append(const char *s) {
    if (!g_log_lock_init) { KeInitializeSpinLock(&g_log_lock); g_log_lock_init = true; }
    KIRQL irql = KeAcquireSpinLockRaiseToDpc(&g_log_lock);
    while (*s && g_log_pos + 3 < sizeof(g_log)) g_log[g_log_pos++] = *s++;
    if (g_log_pos + 3 < sizeof(g_log)) { g_log[g_log_pos++] = '\r'; g_log[g_log_pos++] = '\n'; }
    g_log[g_log_pos] = '\0';
    KeReleaseSpinLock(&g_log_lock, irql);
}

static NTSTATUS log_flush(void) {
    UNICODE_STRING path; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK iosb; HANDLE hFile = NULL;
    RtlInitUnicodeString(&path, (PCWSTR)L"\\??\\C:\\PianoA830.log");
    memset(&oa, 0, sizeof(oa));
    oa.Length = sizeof(oa); oa.ObjectName = &path; oa.Attributes = OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE;
    NTSTATUS st = ZwCreateFile(&hFile, GENERIC_WRITE | SYNCHRONIZE, &oa, &iosb, NULL,
                               0x80, FILE_SHARE_READ | 2, 3 /* FILE_OPEN_IF */,
                               FILE_SYNCHRONOUS_IO_NONALERT | 2, NULL, 0);
    if (st == STATUS_SUCCESS && hFile) {
        LARGE_INTEGER off0; off0.QuadPart = 0;
        ZwWriteFile(hFile, NULL, NULL, NULL, &iosb, g_log, (ULONG)sizeof(g_log), &off0, NULL);
        ZwFlushBuffersFile(hFile, &iosb);
        ZwClose(hFile);
    }
    return st;
}

extern "C" void IOLog(const char *fmt, ...) {
    char b[256];
    va_list ap; va_start(ap, fmt);
    vsnprintf(b, sizeof(b), fmt, ap);
    va_end(ap);
    size_t n = strlen(b);
    while (n > 0 && (b[n - 1] == '\n' || b[n - 1] == '\r')) b[--n] = '\0';
    log_append(b);
}

/* ---- Timing & Delay ---- */
static void win_delay_us(uint32_t us) {
    LARGE_INTEGER freq, t0, t1;
    t0 = KeQueryPerformanceCounter(&freq);
    if (freq.QuadPart <= 0) freq.QuadPart = 19200000LL;
    LONGLONG ticks = (freq.QuadPart * (LONGLONG)us + 999999LL) / 1000000LL;
    do { t1 = KeQueryPerformanceCounter(NULL); } while ((t1.QuadPart - t0.QuadPart) < ticks);
}
static void win_sleep_us(uint32_t us) {
    if (us >= 1000) {
        LARGE_INTEGER iv; iv.QuadPart = -10LL * (LONGLONG)us;
        KeDelayExecutionThread(0, 0, &iv);
    } else if (us > 0) {
        win_delay_us(us);
    }
}
extern "C" {
void IODelay(uint32_t us) { win_delay_us(us); }
void IOSleep(uint32_t ms) { win_sleep_us(ms * 1000u); }
uint64_t mach_absolute_time(void) {
    uint64_t v; __asm__ volatile("isb\n\tmrs %0, cntvct_el0" : "=r"(v) :: "memory"); return v;
}
void clock_get_uptime(uint64_t *r) { *r = mach_absolute_time(); }
void absolutetime_to_nanoseconds(uint64_t abstime, uint64_t *r) {
    *r = (abstime * 1000000000ULL) / 19200000ULL;
}
void nanoseconds_to_absolutetime(uint64_t ns, uint64_t *r) {
    *r = (ns * 19200000ULL) / 1000000000ULL;
}
void delay_for_interval(uint32_t interval, uint32_t scale) {
    uint64_t ns = (uint64_t)interval * (uint64_t)scale;
    win_sleep_us((uint32_t)((ns + 999ULL) / 1000ULL));
}
}

/* ---- Allocators & Locks ---- */
extern "C" {
void *IOMalloc(size_t size) { return ExAllocatePoolWithTag(0, size ? size : 1, '830M'); }
void *IOMallocZero(size_t size) {
    void *p = ExAllocatePoolWithTag(0, size ? size : 1, '830M');
    if (p && size) memset(p, 0, size);
    return p;
}
void IOFree(void *p, size_t) { if (p) ExFreePoolWithTag(p, '830M'); }
void *IOMallocData(size_t size) { return IOMallocZero(size); }
void IOFreeData(void *p, size_t s) { IOFree(p, s); }
void *kalloc_data(size_t size, int) { return IOMallocZero(size); }
void kfree_data(void *p, size_t s) { IOFree(p, s); }

void bzero_phys(uint64_t phys, uint32_t bytes) {
    PHYSICAL_ADDRESS pa; pa.QuadPart = (LONGLONG)phys;
    void *va = MmMapIoSpace(pa, bytes, 0);
    if (va) { memset(va, 0, bytes); __asm__ volatile("dsb sy" ::: "memory"); MmUnmapIoSpace(va, bytes); }
}

struct _IOLock { KMUTEX mtx; };
IOLock *IOLockAlloc(void) {
    IOLock *l = (IOLock *)IOMallocZero(sizeof(IOLock));
    if (l) KeInitializeMutex(&l->mtx, 0);
    return l;
}
void IOLockFree(IOLock *l) { IOFree(l, sizeof(IOLock)); }
void IOLockLock(IOLock *l) { if (l) KeWaitForSingleObject(&l->mtx, 0, 0, 0, NULL); }
int IOLockTryLock(IOLock *l) {
    if (!l) return 0;
    LARGE_INTEGER z; z.QuadPart = 0;
    return KeWaitForSingleObject(&l->mtx, 0, 0, 0, &z) == 0 ? 1 : 0;
}
void IOLockUnlock(IOLock *l) { if (l) KeReleaseMutex(&l->mtx, 0); }
int IOLockSleep(IOLock *l, void *, int) {
    if (l) IOLockUnlock(l);
    win_sleep_us(1000);
    if (l) IOLockLock(l);
    return THREAD_AWAKENED;
}
int IOLockSleepDeadline(IOLock *l, void *, uint64_t, int) { return IOLockSleep(l, nullptr, 0); }
void IOLockWakeup(IOLock *, void *, bool) {}

struct _IORecursiveLock { KMUTEX mtx; };
IORecursiveLock *IORecursiveLockAlloc(void) { return (IORecursiveLock *)IOLockAlloc(); }
void IORecursiveLockFree(IORecursiveLock *l) { IOLockFree((IOLock *)l); }
void IORecursiveLockLock(IORecursiveLock *l) { IOLockLock((IOLock *)l); }
void IORecursiveLockUnlock(IORecursiveLock *l) { IOLockUnlock((IOLock *)l); }

struct _IOSimpleLock { KSPIN_LOCK sp; };
IOSimpleLock *IOSimpleLockAlloc(void) {
    IOSimpleLock *l = (IOSimpleLock *)IOMallocZero(sizeof(IOSimpleLock));
    if (l) KeInitializeSpinLock(&l->sp);
    return l;
}
void IOSimpleLockFree(IOSimpleLock *l) { IOFree(l, sizeof(IOSimpleLock)); }
IOInterruptState IOSimpleLockLockDisableInterrupt(IOSimpleLock *l) {
    return l ? (IOInterruptState)KeAcquireSpinLockRaiseToDpc(&l->sp) : 0;
}
void IOSimpleLockUnlockEnableInterrupt(IOSimpleLock *l, IOInterruptState s) {
    if (l) KeReleaseSpinLock(&l->sp, (KIRQL)s);
}

/* Wait / Thread / Call */
static uint64_t g_wait_deadline = 0;
wait_result_t assert_wait_deadline(event_t, int, uint64_t deadline) { g_wait_deadline = deadline; return THREAD_WAITING; }
wait_result_t assert_wait_timeout(event_t, int, uint32_t interval, uint32_t scale) {
    uint64_t ticks = 0; nanoseconds_to_absolutetime((uint64_t)interval * (uint64_t)scale, &ticks);
    g_wait_deadline = mach_absolute_time() + ticks;
    return THREAD_WAITING;
}
wait_result_t thread_block(thread_continue_t) {
    if (g_wait_deadline && mach_absolute_time() >= g_wait_deadline) return THREAD_TIMED_OUT;
    win_sleep_us(500);
    return (g_wait_deadline && mach_absolute_time() >= g_wait_deadline) ? THREAD_TIMED_OUT : THREAD_AWAKENED;
}
int clear_wait(void *, wait_result_t) { return 0; }
void thread_wakeup(event_t) {}
thread_t current_thread(void) { return (thread_t)1; }
void thread_deallocate(thread_t) {}
IOReturn kernel_thread_start(void (*f)(void *, int), void *arg, thread_t *t) {
    if (t) *t = (thread_t)1;
    HANDLE h = NULL;
    NTSTATUS st = PsCreateSystemThread(&h, 0x1FFFFF, NULL, NULL, NULL, (void (*)(PVOID))f, arg);
    if (st == STATUS_SUCCESS && h) ZwClose(h);
    return st == STATUS_SUCCESS ? kIOReturnSuccess : kIOReturnError;
}
int proc_selfpid(void) { return 0; }

struct thread_call { void (*fn)(void *, void *); void *p0; };
thread_call_t thread_call_allocate_with_options(void (*fn)(void *, void *), void *p0, unsigned, unsigned) {
    thread_call *c = (thread_call *)IOMallocZero(sizeof(thread_call));
    if (c) { c->fn = fn; c->p0 = p0; }
    return c;
}
bool thread_call_enter(thread_call_t c) { if (c && c->fn) c->fn(c->p0, nullptr); return false; }
bool thread_call_enter_delayed(thread_call_t, uint64_t) { return false; }
bool thread_call_cancel(thread_call_t) { return false; }
bool thread_call_cancel_wait(thread_call_t) { return false; }
bool thread_call_free(thread_call_t c) { IOFree(c, sizeof(thread_call)); return true; }

vm_offset_t phystokv(uint64_t pa) {
    PHYSICAL_ADDRESS p; p.QuadPart = (LONGLONG)pa;
    return (vm_offset_t)MmMapIoSpace(p, 4096, 1 /* MmCached */);
}
void pmap_set_cache_attributes(ppnum_t, unsigned int) {}
unsigned int pmap_cache_attributes(ppnum_t) { return 1; }
bool PE_parse_boot_argn(const char *arg, void *ptr, int len) {
    if (!strcmp(arg, "piano-gpu-status") && len >= 4) { *(uint32_t *)ptr = 2; return true; }
    return false;
}
}

/* ---- IOKit Memory Descriptors ---- */
class WinMemoryMap final : public IOMemoryMap {
    uint64_t va_ = 0; size_t bytes_ = 0; bool unmap_io_ = false;
public:
    WinMemoryMap(uint64_t va, size_t bytes, bool unmap_io) : va_(va), bytes_(bytes), unmap_io_(unmap_io) {}
    IOVirtualAddress getVirtualAddress() override { return va_; }
    void release() override {
        if (unmap_io_ && va_) MmUnmapIoSpace((PVOID)va_, bytes_);
        delete this;
    }
};

class WinBufferMemory final : public IOBufferMemoryDescriptor {
    uint8_t *va_ = nullptr;
    uint64_t pa_ = 0;
    size_t bytes_ = 0;
    PMDL mdl_ = nullptr;
    uint32_t refs_ = 1;
    int cache_type_ = 2; /* MmWriteCombined */
public:
    WinBufferMemory(uint8_t *va, uint64_t pa, size_t bytes, PMDL mdl, int ct)
        : va_(va), pa_(pa), bytes_(bytes), mdl_(mdl), cache_type_(ct) {}
    ~WinBufferMemory() override {
        if (mdl_) { MmFreePagesFromMdl(mdl_); ExFreePoolWithTag(mdl_, 'LDMm'); }
        else if (va_) MmFreeContiguousMemory(va_);
    }
    void retain() override { __atomic_add_fetch(&refs_, 1, __ATOMIC_RELAXED); }
    void release() override { if (__atomic_sub_fetch(&refs_, 1, __ATOMIC_ACQ_REL) == 0) delete this; }
    IOReturn prepare(IODirection) override { return kIOReturnSuccess; }
    IOReturn complete(IODirection) override { return kIOReturnSuccess; }
    IOByteCount getLength() const override { return bytes_; }
    void *getBytesNoCopy() override { return va_; }
    void *getBytesNoCopy(IOByteCount start, IOByteCount) override { return va_ ? va_ + start : nullptr; }
    uint64_t getPhysicalSegment(IOByteCount offset, IOByteCount *length, IOOptionBits) override {
        if (offset >= bytes_) return 0;
        if (pa_) {
            if (length) *length = bytes_ - offset;
            return pa_ + offset;
        }
        if (mdl_) {
            const uintptr_t *pfns = (const uintptr_t *)(mdl_ + 1);
            size_t pg = offset >> 12;
            if (length) *length = 4096 - (offset & 4095);
            return ((uint64_t)pfns[pg] << 12) + (offset & 4095);
        }
        return 0;
    }
    IOMemoryMap *map(IOOptionBits) override { return new WinMemoryMap((uint64_t)va_, bytes_, false); }
    void *mapToUser(size_t *out_bytes) {
        if (!mdl_) {
            mdl_ = IoAllocateMdl(va_, (ULONG)bytes_, 0, 0, NULL);
            if (!mdl_) return nullptr;
            MmProbeAndLockPages(mdl_, 0 /* KernelMode */, 2 /* IoModifyAccess */);
        }
        PVOID uva = MmMapLockedPagesSpecifyCache(mdl_, 1 /* UserMode */, cache_type_, NULL, 0, 16 /* NormalPagePriority */);
        if (out_bytes) *out_bytes = bytes_;
        return uva;
    }
};

IOBufferMemoryDescriptor *IOBufferMemoryDescriptor::inTaskWithPhysicalMask(task_t, IOOptionBits options, IOByteCount capacity, uint64_t physicalMask) {
    if (!capacity) return nullptr;
    int ct = (options & kIOMapWriteCombineCache) ? 2 : 1;
    PHYSICAL_ADDRESS lo, hi, bd;
    lo.QuadPart = 0;
    uint64_t hi_u64 = physicalMask ? physicalMask : 0xFFFFFFFFFFULL;
    if (hi_u64 > 0x7FFFFFFFFFFFFFFFULL) hi_u64 = 0x7FFFFFFFFFFFFFFFULL;
    hi.QuadPart = (LONGLONG)hi_u64;
    bd.QuadPart = 0;
    uint8_t *va = (uint8_t *)MmAllocateContiguousMemorySpecifyCache(capacity, lo, hi, bd, ct);
    if (!va && ct != 0) va = (uint8_t *)MmAllocateContiguousMemorySpecifyCache(capacity, lo, hi, bd, 0);
    if (!va) {
        IOLog("PianoA830: alloc fail cap=0x%llx hi=0x%llx ct=%d",
              (unsigned long long)capacity, (unsigned long long)hi.QuadPart, ct);
        log_flush();
        return nullptr;
    }
    memset(va, 0, capacity);
    uint64_t pa = (uint64_t)MmGetPhysicalAddress(va).QuadPart;
    return new WinBufferMemory(va, pa, capacity, nullptr, ct);
}

IOBufferMemoryDescriptor *IOBufferMemoryDescriptor::inTaskWithOptions(task_t, IOOptionBits options, IOByteCount capacity, IOByteCount) {
    return inTaskWithPhysicalMask(kernel_task, options, capacity, 0xFFFFFFFFFLL);
}

class WinDeviceMemory final : public IODeviceMemory {
    uint64_t phys_ = 0; size_t bytes_ = 0; uint32_t refs_ = 1;
public:
    WinDeviceMemory(uint64_t p, size_t b) : phys_(p), bytes_(b) {}
    void retain() override { __atomic_add_fetch(&refs_, 1, __ATOMIC_RELAXED); }
    void release() override { if (__atomic_sub_fetch(&refs_, 1, __ATOMIC_ACQ_REL) == 0) delete this; }
    IOReturn prepare(IODirection) override { return kIOReturnSuccess; }
    IOReturn complete(IODirection) override { return kIOReturnSuccess; }
    IOByteCount getLength() const override { return bytes_; }
    uint64_t getPhysicalSegment(IOByteCount offset, IOByteCount *length, IOOptionBits) override {
        if (length) *length = bytes_ - offset;
        return phys_ + offset;
    }
    IOMemoryMap *map(IOOptionBits) override {
        PHYSICAL_ADDRESS pa; pa.QuadPart = (LONGLONG)phys_;
        PVOID va = MmMapIoSpace(pa, bytes_, 2 /* MmWriteCombined */);
        if (!va) va = MmMapIoSpace(pa, bytes_, 0 /* MmNonCached */);
        if (!va) va = MmMapIoSpace(pa, bytes_, 1 /* MmCached */);
        if (!va) va = MmMapIoSpaceEx(pa, bytes_, 0x404 /* PAGE_READWRITE | PAGE_WRITECOMBINE */);
        if (!va) va = MmMapIoSpaceEx(pa, bytes_, 0x204 /* PAGE_READWRITE | PAGE_NOCACHE */);
        if (!va) va = MmMapIoSpaceEx(pa, bytes_, 0x04  /* PAGE_READWRITE */);
        if (!va) {
            UNICODE_STRING name; RtlInitUnicodeString(&name, (PCWSTR)L"\\Device\\PhysicalMemory");
            OBJECT_ATTRIBUTES oa = {}; oa.Length = sizeof(oa); oa.ObjectName = &name;
            oa.Attributes = OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE;
            HANDLE hSec = NULL;
            if (ZwOpenSection(&hSec, 0x0006, &oa) == STATUS_SUCCESS && hSec) {
                size_t vsz = bytes_;
                LARGE_INTEGER off; off.QuadPart = (LONGLONG)phys_;
                NTSTATUS st = ZwMapViewOfSection(hSec, (HANDLE)-1, &va, 0, bytes_, &off, &vsz, 1, 0, 0x404);
                if (st != STATUS_SUCCESS || !va) {
                    va = NULL; vsz = bytes_; off.QuadPart = (LONGLONG)phys_;
                    st = ZwMapViewOfSection(hSec, (HANDLE)-1, &va, 0, bytes_, &off, &vsz, 1, 0, 0x204);
                }
                if (st != STATUS_SUCCESS || !va) {
                    va = NULL; vsz = bytes_; off.QuadPart = (LONGLONG)phys_;
                    st = ZwMapViewOfSection(hSec, (HANDLE)-1, &va, 0, bytes_, &off, &vsz, 1, 0, 0x04);
                }
                ZwClose(hSec);
                if (st != STATUS_SUCCESS) va = NULL;
            }
        }
        if (!va) { IOLog("PianoA830: devmap fail pa=0x%llx sz=0x%zx", (unsigned long long)phys_, bytes_); log_flush(); }
        return va ? new WinMemoryMap((uint64_t)va, bytes_, true) : nullptr;
    }
};
IODeviceMemory *IODeviceMemory::withRange(uint64_t start, uint64_t length) {
    return new WinDeviceMemory(start, (size_t)length);
}
IOMemoryDescriptor *IOMemoryDescriptor::withAddressRange(uint64_t addr, uint64_t len, IOOptionBits, task_t task) {
    return task ? nullptr : new WinDeviceMemory(addr, (size_t)len);
}
IOMultiMemoryDescriptor *IOMultiMemoryDescriptor::withDescriptors(IOMemoryDescriptor **, uint32_t, IODirection, bool) { return nullptr; }

/* ---- Adreno830Os Table for Windows ---- */
static uint64_t os_now_us(void) { return (mach_absolute_time() * 1000000ULL) / 19200000ULL; }
static volatile void *os_map(uint64_t phys, uint64_t bytes, uint32_t mode) {
    PHYSICAL_ADDRESS pa; pa.QuadPart = (LONGLONG)phys;
    return MmMapIoSpace(pa, (size_t)bytes, mode == Adreno830MapWriteCombined ? 2 : 0);
}
static void os_unmap(volatile void *va, uint64_t bytes) { if (va) MmUnmapIoSpace((PVOID)va, (size_t)bytes); }
static int os_smc(void *, uint64_t regs[8]) {
    register uint64_t x0 __asm__("x0") = regs[0];
    register uint64_t x1 __asm__("x1") = regs[1];
    register uint64_t x2 __asm__("x2") = regs[2];
    register uint64_t x3 __asm__("x3") = regs[3];
    register uint64_t x4 __asm__("x4") = regs[4];
    register uint64_t x5 __asm__("x5") = regs[5];
    register uint64_t x6 __asm__("x6") = regs[6];
    register uint64_t x7 __asm__("x7") = regs[7];
    __asm__ volatile("smc #0" : "+r"(x0), "+r"(x1), "+r"(x2), "+r"(x3), "+r"(x4), "+r"(x5), "+r"(x6), "+r"(x7) :: "memory");
    regs[0] = x0; regs[1] = x1; regs[2] = x2; regs[3] = x3;
    regs[4] = x4; regs[5] = x5; regs[6] = x6; regs[7] = x7;
    return (int)(int64_t)x0;
}
static IOReturn os_thread_start(void (*body)(void *), void *arg) {
    HANDLE h = NULL;
    NTSTATUS st = PsCreateSystemThread(&h, 0x1FFFFF, NULL, NULL, NULL, (void (*)(PVOID))body, arg);
    if (st == STATUS_SUCCESS && h) ZwClose(h);
    return st == STATUS_SUCCESS ? kIOReturnSuccess : kIOReturnError;
}
static void *os_call_alloc(void (*fn)(void *), void *arg) {
    return thread_call_allocate_with_options((void (*)(void *, void *))fn, arg, 1, 1);
}
static void os_call_enter(void *c) { thread_call_enter((thread_call_t)c); }
static IOReturn os_spi_attach(uint32_t, bool, void (*)(void *), void *, uint32_t *, uint64_t *) { return kIOReturnSuccess; }
static IOReturn os_spi_dis(uint32_t) { return kIOReturnSuccess; }
static IOReturn os_spi_en(uint32_t) { return kIOReturnSuccess; }
static uint64_t os_spi_cnt(uint32_t) { return 0; }
static uintptr_t os_irq_dis(void) { uintptr_t f; __asm__ volatile("mrs %0, daif\n\tmsr daifset, #2" : "=r"(f) :: "memory"); return f; }
static void os_irq_res(uintptr_t f) { __asm__ volatile("msr daif, %0" :: "r"(f) : "memory"); }
static IOReturn os_metal_prep(Adreno830MetalReport *r) { if (r) r->step = 5; return kIOReturnSuccess; }
static IOReturn os_metal_comm(Adreno830MetalReport *) { return kIOReturnSuccess; }
static void os_metal_disc(void) {}

static const Adreno830Os kWinOs = {
    os_now_us, win_delay_us, win_sleep_us, os_map, os_unmap, os_smc,
    (void *(*)(void))IOLockAlloc, (void (*)(void *))IOLockLock, (void (*)(void *))IOLockUnlock,
    [](const void *, uint32_t us) { win_sleep_us(us); }, [](const void *) {},
    os_thread_start, os_call_alloc, os_call_enter,
    os_spi_attach, os_spi_dis, os_spi_en, os_spi_cnt,
    mach_absolute_time, os_irq_dis, os_irq_res,
    os_metal_prep, os_metal_comm, os_metal_disc
};

/* ---- Published GPU state & NativeAdrenoPublish hooks ---- */
static struct {
    bool ready;
    NativeAdrenoVm *vm;
    NativeAdrenoSubmit *submit;
    NativeAdrenoRing *ring;
    const NativeAdrenoRingClock *clock;
    const NativeAdrenoTimer *timer;
    NativeAdrenoAbiDeviceInfo info;
    uint32_t input_bits;
    uint32_t output_bits;
} g_pub;

IOReturn native_adreno_publish(NativeAdrenoVm *vm, NativeAdrenoSubmit *submit, NativeAdrenoRing *ring,
    const NativeAdrenoRingClock *clock, const NativeAdrenoTimer *timer, const NativeAdrenoAbiDeviceInfo *info,
    uint32_t input_bits, uint32_t output_bits) {
    g_pub.vm = vm; g_pub.submit = submit; g_pub.ring = ring;
    g_pub.clock = clock; g_pub.timer = timer;
    if (info) g_pub.info = *info;
    g_pub.input_bits = input_bits; g_pub.output_bits = output_bits;
    g_pub.ready = true;
    IOLog("PianoA830: published GPU chip_id=0x%08x gmem=%u input=%u output=%u",
          g_pub.info.chip_id, g_pub.info.gmem_bytes, input_bits, output_bits);
    log_flush();
    return kIOReturnSuccess;
}
void native_adreno_publish_status(const Adreno830Status *) {}
unsigned native_adreno_report_rows(char rows[3][68]) { (void)rows; return 0; }
uint32_t native_adreno_publish_stats(uint32_t *closed) { if (closed) *closed = 0; return 0; }
IOService *native_adreno_published_service(void) { return nullptr; }
int native_adreno_failure_line(unsigned, unsigned, char *, size_t) { return 0; }
int native_adreno_residency_line(unsigned, bool, char *, size_t) { return 0; }
void native_adreno_note_property_read(const char *) {}
bool native_adreno_note_page_fault(uint64_t, uint32_t, uint32_t, bool) { return false; }
void native_adreno_retire_completed(void) {
    if (g_pub.submit) g_pub.submit->retireCompleted();
}
void native_adreno_recovery_begin(bool) {}
void native_adreno_recovery_end(bool) {}
void native_adreno_recovery_begin_replay(void) {}
uint32_t native_adreno_recovery_plan(bool, uint32_t *) { return 0; }
IOReturn native_adreno_recovery_replay(uint32_t *) { return kIOReturnSuccess; }
extern "C" uint32_t native_adreno_coherent_imports(void) { return 0; }

/* ---- Board setup & bringup ---- */
static const uint32_t g_ddr_kbps[] = PIANO_GPU_DDR_KBPS;
static const Adreno830Level g_bin0[] = PIANO_GPU_BIN0_LEVELS, g_bin1[] = PIANO_GPU_BIN1_LEVELS,
    g_bin2[] = PIANO_GPU_BIN2_LEVELS, g_bin3[] = PIANO_GPU_BIN3_LEVELS,
    g_bin4[] = PIANO_GPU_BIN4_LEVELS, g_bin5[] = PIANO_GPU_BIN5_LEVELS;
static const Adreno830Level *const g_bin_levels[Adreno830BinCount] = { g_bin0, g_bin1, g_bin2, g_bin3, g_bin4, g_bin5 };
static const uint8_t g_bin_counts[Adreno830BinCount] = {
    PIANO_GPU_BIN0_COUNT, PIANO_GPU_BIN1_COUNT, PIANO_GPU_BIN2_COUNT,
    PIANO_GPU_BIN3_COUNT, PIANO_GPU_BIN4_COUNT, PIANO_GPU_BIN5_COUNT
};
static const uint8_t kShaAqe[32] = {0xf0,0x4c,0xb9,0x7e,0x1e,0x62,0x9b,0x90,0x03,0xa2,0x6c,0x56,0x70,0xb8,0xf7,0xe5,0xb7,0xbf,0xec,0xa9,0x5d,0x35,0xb2,0xab,0xd5,0x81,0xfd,0x86,0x72,0xef,0xed,0x20};
static const uint8_t kShaGmu[32] = {0x1a,0xd8,0x17,0x5e,0x6c,0xd0,0x1e,0xa7,0x6c,0x64,0xd2,0x0b,0x83,0x60,0x00,0x38,0xc5,0x2d,0xd2,0x98,0x44,0xb4,0x8d,0x57,0xb1,0x1b,0x76,0x9b,0x03,0x88,0x63,0xa5};
static const uint8_t kShaSqe[32] = {0x9c,0x8f,0x00,0x9b,0xea,0x11,0x2d,0x7c,0x06,0xdd,0x2c,0xcb,0x67,0xe8,0x89,0x99,0x94,0x59,0xe5,0x3b,0x92,0xf0,0xf4,0x85,0x9f,0x5e,0xa0,0xdb,0x06,0x7a,0xd6,0xb5};
static const uint8_t kShaZap[32] = {0xa1,0x8d,0x1d,0xb6,0x87,0x9a,0x73,0x30,0x3c,0xe2,0x76,0x4b,0xbc,0xe2,0xb7,0x57,0xd2,0xb5,0x29,0xa6,0xd6,0x89,0x26,0x17,0x29,0xd1,0xe2,0x49,0xb7,0xd7,0x5a,0x60};

static Adreno830Firmware make_fw(const uint8_t *b, uint64_t n, const uint8_t *sha) {
    Adreno830Firmware f = { b, n, {} };
    memcpy(f.sha256, sha, 32);
    return f;
}

static void GpuWorkerThread(PVOID) {
    win_sleep_us(7000000);
    IOLog("PianoA830: worker awake");
    for (int i = 0; i < 60; ++i) {
        if (log_flush() == STATUS_SUCCESS) break;
        win_sleep_us(500000);
    }
    static Adreno830Board b;
    memset(&b, 0, sizeof(b));
    b.magic = Adreno830BoardMagic;
    b.version = Adreno830BoardVersion;
    Adreno830KnobDefaults(&b.knobs);
    b.gpu = PIANO_GPU_WINDOW_GPU;
    b.rscc = PIANO_GPU_WINDOW_RSCC;
    b.cx_dbgc = PIANO_GPU_WINDOW_CX_DBGC;
    b.cx_misc = PIANO_GPU_WINDOW_CX_MISC;
    b.gmu = PIANO_GPU_WINDOW_GMU;
    b.gmu_ao = PIANO_GPU_WINDOW_GMU_AO;
    b.gpucc = PIANO_GPU_WINDOW_GPUCC;
    b.gcc = PIANO_GPU_WINDOW_GCC;
    b.smmu = PIANO_GPU_WINDOW_SMMU;
    b.cmd_db = PIANO_GPU_WINDOW_CMD_DB;
    b.smem = PIANO_GPU_WINDOW_SMEM;
    b.zap = PIANO_GPU_WINDOW_ZAP;
    b.qfprom = PIANO_GPU_WINDOW_QFPROM;
    b.rsc_drv2 = PIANO_GPU_WINDOW_RSC_DRV2;
    b.aoss_msgram = PIANO_GPU_WINDOW_AOSS_MSGRAM;
    b.ipcc = PIANO_GPU_WINDOW_IPCC;
    b.tsens_tm = PIANO_GPU_WINDOW_TSENS_TM;
    const Adreno830Window llcc[] = PIANO_GPU_WINDOW_LLCC;
    for (unsigned i = 0; i < Adreno830LlccWindows; ++i) b.llcc[i] = llcc[i];
    b.chip_id = PIANO_GPU_CHIP_ID;
    b.soc_id = PIANO_GPU_SOC_ID;
    b.irq_gpu = PIANO_GPU_IRQ_GPU;
    b.irq_cx_host = PIANO_GPU_IRQ_CX_HOST;
    b.irq_hfi = PIANO_GPU_IRQ_HFI;
    b.irq_gmu = PIANO_GPU_IRQ_GMU;
    b.irq_smmu_global = PIANO_GPU_IRQ_SMMU_GLOBAL;
    const uint32_t banks[] = PIANO_GPU_IRQ_SMMU_CB;
    for (unsigned i = 0; i < 4; ++i) b.irq_smmu_cb[i] = banks[i];
    b.irq_scm_waitq = PIANO_GPU_IRQ_SCM_WAITQ;
    b.sid_gpu = PIANO_GPU_SID_GPU;
    b.sid_lpac = PIANO_GPU_SID_LPAC;
    b.sid_gmu = PIANO_GPU_SID_GMU;
    b.slot_gpu = 0; b.slot_lpac = 3; b.slot_gmu = 1;
    b.cb_gpu = 0; b.cb_gmu = 2;
    b.smmu_actlr = 0x303;
    b.pool_mib = 256;
    b.qfprom_speedbin_offset = PIANO_GPU_QFPROM_SPEEDBIN_OFFSET;
    b.speedbin_bits = PIANO_GPU_SPEEDBIN_BITS;
    const uint32_t speed[] = PIANO_GPU_BIN_SPEED, skuCount[] = PIANO_GPU_BIN_SKU_COUNT,
                   sku[][Adreno830BinSkus] = PIANO_GPU_BIN_SKU, initial[] = PIANO_GPU_BIN_INITIAL;
    for (unsigned i = 0; i < Adreno830BinCount; ++i) {
        b.levels[i] = g_bin_levels[i];
        b.level_count[i] = g_bin_counts[i];
        b.initial_level[i] = (uint8_t)initial[i];
        b.bin_speed[i] = speed[i];
        b.bin_sku_count[i] = skuCount[i];
        for (unsigned k = 0; k < Adreno830BinSkus; ++k) b.bin_sku[i][k] = sku[i][k];
    }
    b.common_level_count = PIANO_GPU_COMMON_LEVEL_COUNT;
    b.ddr_kbps = g_ddr_kbps;
    b.ddr_levels = (uint8_t)PIANO_GPU_DDR_KBPS_COUNT;
    const uint32_t cnoc[] = PIANO_GPU_CNOC_LEVELS, gmuKhz[] = PIANO_GPU_GMU_KHZ, gmuVlvl[] = PIANO_GPU_GMU_VLVL;
    for (unsigned i = 0; i < 2; ++i) { b.cnoc_levels[i] = cnoc[i]; b.gmu_khz[i] = gmuKhz[i]; b.gmu_vlvl[i] = gmuVlvl[i]; }
    b.ubwc_mode = PIANO_GPU_UBWC_MODE;
    b.min_access_length = PIANO_GPU_MIN_ACCESS_LENGTH;
    b.highest_bank_bit = 16;
    b.gmu_fw = make_fw(native_adreno_firmware_image, native_adreno_firmware_image_size, kShaGmu);
    b.sqe_fw = make_fw(native_adreno_sqe_firmware_image, native_adreno_sqe_firmware_image_size, kShaSqe);
    b.aqe_fw = make_fw(native_adreno_aqe_firmware_image, native_adreno_aqe_firmware_image_size, kShaAqe);
    b.zap_fw = make_fw(native_adreno_zap_image, native_adreno_zap_image_size, kShaZap);

    IOLog("PianoA830: pre-adreno830_start");
    log_flush();
    IOReturn r = adreno830_start(&b);
    const Adreno830Failure *f = adreno830_last_failure();
    IOLog("PianoA830: adreno830_start rc=%d running=%d fail(stage=%u step=%u reason=%u ior=%d reg=0x%llx val=0x%llx exp=0x%llx)",
          r, (int)adreno830_running(), f ? f->stage : 0, f ? f->step : 0, f ? f->reason : 0,
          f ? f->ior : 0, f ? (unsigned long long)f->reg : 0ULL,
          f ? (unsigned long long)f->value : 0ULL, f ? (unsigned long long)f->expect : 0ULL);
    log_flush();
    PsTerminateSystemThread(STATUS_SUCCESS);
}

/* ---- \\.\PianoA830 IOCTL Dispatch ---- */
struct WinClientCtx {
    NativeAdrenoUserClient core;
    NativeAdrenoStatus status;
    IOLock *lock;
};
#define IOCTL_PIANO_A830(m) (((FILE_DEVICE_UNKNOWN) << 16) | ((0x800 + (m)) << 2))

static NTSTATUS DispatchCreate(PDEVICE_OBJECT, PIRP irp) {
    NTSTATUS st = STATUS_SUCCESS;
    PIO_STACK_LOCATION sp = *(PIO_STACK_LOCATION *)((uint8_t *)irp + 0xB8);
    WinClientCtx *ctx = new WinClientCtx;
    if (!ctx || !g_pub.ready) {
        if (ctx) delete ctx;
        st = STATUS_INSUFFICIENT_RESOURCES;
    } else {
        ctx->lock = IOLockAlloc();
        IOReturn r = ctx->core.open(NativeAdrenoAbiVersion, g_pub.vm, g_pub.submit, g_pub.ring,
                                    g_pub.input_bits, g_pub.output_bits, 4096);
        if (r == kIOReturnSuccess) {
            if (g_pub.timer) ctx->core.attachTimer(g_pub.timer);
            ctx->core.attachDeviceInfo(&g_pub.info);
            ctx->core.attachStatus(&ctx->status);
            sp->FileObject->FsContext = ctx;
        } else { IOLockFree(ctx->lock); delete ctx; st = STATUS_UNSUCCESSFUL; }
    }
    irp->IoStatus.Status = st; irp->IoStatus.Information = 0;
    IofCompleteRequest(irp, 0);
    return st;
}

static NTSTATUS DispatchClose(PDEVICE_OBJECT, PIRP irp) {
    PIO_STACK_LOCATION sp = *(PIO_STACK_LOCATION *)((uint8_t *)irp + 0xB8);
    WinClientCtx *ctx = (WinClientCtx *)sp->FileObject->FsContext;
    if (ctx) {
        IOLockLock(ctx->lock);
        ctx->core.close();
        IOLockUnlock(ctx->lock);
        IOLockFree(ctx->lock);
        delete ctx;
        sp->FileObject->FsContext = nullptr;
    }
    irp->IoStatus.Status = STATUS_SUCCESS; irp->IoStatus.Information = 0;
    IofCompleteRequest(irp, 0);
    return STATUS_SUCCESS;
}

static NTSTATUS DispatchIoctl(PDEVICE_OBJECT, PIRP irp) {
    PIO_STACK_LOCATION sp = *(PIO_STACK_LOCATION *)((uint8_t *)irp + 0xB8);
    WinClientCtx *ctx = (WinClientCtx *)sp->FileObject->FsContext;
    ULONG code = sp->Parameters.DeviceIoControl.IoControlCode;
    ULONG in_len = sp->Parameters.DeviceIoControl.InputBufferLength;
    ULONG out_len = sp->Parameters.DeviceIoControl.OutputBufferLength;
    PVOID buf = irp->AssociatedIrp.SystemBuffer;
    NTSTATUS st = STATUS_INVALID_DEVICE_REQUEST;
    uintptr_t info_len = 0;

    if (!ctx || !g_pub.ready) {
        irp->IoStatus.Status = STATUS_INVALID_PARAMETER; irp->IoStatus.Information = 0;
        IofCompleteRequest(irp, 0);
        return STATUS_INVALID_PARAMETER;
    }

    uint32_t method = (code >> 2) & 0xfffu;
    if (method >= 0x800) method -= 0x800;
    IOLockLock(ctx->lock);
    IOReturn r = kIOReturnUnsupported;
    if (method == NativeAdrenoMethodBoCpuMap) {
        if (in_len >= sizeof(NativeAdrenoAbiBoCpuMap) && out_len >= 16) {
            uint64_t handle = ((const NativeAdrenoAbiBoCpuMap *)buf)->handle;
            NativeAdrenoAbiBoCpuMap req = { handle };
            NativeAdrenoAbiBoCpuMapReply rep = {};
            r = ctx->core.cpuMap(&req, &rep);
            if (r == kIOReturnSuccess) {
                NativeAdrenoMemory *mem = ctx->core.memoryOf(handle);
                IOMemoryDescriptor *desc = mem ? mem->retainCpuView() : nullptr;
                void *uva = nullptr;
                if (desc) {
                    size_t mb = 0;
                    uva = ((WinBufferMemory *)desc)->mapToUser(&mb);
                    desc->release();
                } else if (mem && mem->kernelVa() && mem->bytes()) {
                    PMDL mdl = IoAllocateMdl(mem->kernelVa(), (ULONG)mem->bytes(), 0, 0, nullptr);
                    if (mdl) {
                        MmBuildMdlForNonPagedPool(mdl);
                        uva = MmMapLockedPagesSpecifyCache(mdl, 1 /* UserMode */, 2 /* MmWriteCombined */, NULL, 0, 16);
                        if (!uva) uva = MmMapLockedPagesSpecifyCache(mdl, 1 /* UserMode */, 1 /* MmCached */, NULL, 0, 16);
                        if (!uva) IoFreeMdl(mdl);
                    }
                }
                if (uva) {
                    uint64_t *out64 = (uint64_t *)buf;
                    out64[0] = (uint64_t)(uintptr_t)uva;
                    out64[1] = rep.bytes;
                    info_len = 16;
                } else {
                    NativeAdrenoAbiBoCpuUnmap ureq = { handle, rep.token, 0 };
                    ctx->core.cpuUnmap(&ureq);
                    r = kIOReturnNoMemory;
                }
            }
        } else r = kIOReturnBadArgument;
    } else {
        size_t req_in = NativeAdrenoUserClient::inputSize(method);
        size_t req_out = NativeAdrenoUserClient::outputSize(method);
        if (in_len >= req_in && out_len >= req_out) {
            r = ctx->core.dispatch(method, buf, req_in, buf, req_out, g_pub.clock);
            if (r == kIOReturnSuccess) info_len = req_out;
        } else {
            r = kIOReturnBadArgument;
        }
    }
    IOLockUnlock(ctx->lock);
    st = (r == kIOReturnSuccess) ? STATUS_SUCCESS : STATUS_UNSUCCESSFUL;
    irp->IoStatus.Status = st;
    irp->IoStatus.Information = info_len;
    IofCompleteRequest(irp, 0);
    return st;
}

static PDEVICE_OBJECT g_dev = NULL;
static void DriverUnload(PDRIVER_OBJECT) {
    UNICODE_STRING sym; RtlInitUnicodeString(&sym, (PCWSTR)L"\\DosDevices\\PianoA830");
    IoDeleteSymbolicLink(&sym);
    if (g_dev) IoDeleteDevice(g_dev);
}

static NTSTATUS DxgkStubOk(...) { return STATUS_SUCCESS; }
static UCHAR DxgkStubFalse(...) { return 0; }

struct KMDDOD_INIT_DATA {
    ULONG Version;
    ULONG Pad;
    PVOID Fn[41];
};

static NTSTATUS PianoA830TryDxgk(PDRIVER_OBJECT drv, PUNICODE_STRING reg) {
    UNICODE_STRING dxg_name;
    RtlInitUnicodeString(&dxg_name, (PCWSTR)L"\\Device\\DxgKrnl");
    PVOID file_obj = NULL;
    PDEVICE_OBJECT dxg_dev = NULL;
    NTSTATUS st = IoGetDeviceObjectPointer(&dxg_name, 0x1F01FFu, &file_obj, &dxg_dev);
    if (st != STATUS_SUCCESS || !dxg_dev) return st;

    typedef NTSTATUS (NTAPI *PFN_DxgkInitDod)(PDRIVER_OBJECT, PUNICODE_STRING, KMDDOD_INIT_DATA *);
    PFN_DxgkInitDod pfn = NULL;
    KEVENT evt; KeInitializeEvent(&evt, 0, 0);
    IO_STATUS_BLOCK iosb = {};
    PIRP irp = IoBuildDeviceIoControlRequest(0x23004Bu, dxg_dev, NULL, 0, &pfn, sizeof(pfn), 1, &evt, &iosb);
    if (!irp) { ObfDereferenceObject(file_obj); return STATUS_INSUFFICIENT_RESOURCES; }
    st = IofCallDriver(dxg_dev, irp);
    if (st == 0x103 /* STATUS_PENDING */) {
        KeWaitForSingleObject(&evt, 0, 0, 0, NULL);
        st = iosb.Status;
    }
    ObfDereferenceObject(file_obj);
    if (st != STATUS_SUCCESS || !pfn) return st ? st : STATUS_UNSUCCESSFUL;

    KMDDOD_INIT_DATA dod = {};
    dod.Version = 0x4002u; /* DXGKDDI_INTERFACE_VERSION_WIN8 */
    for (int i = 0; i < 41; ++i) dod.Fn[i] = (PVOID)DxgkStubOk;
    dod.Fn[5] = (PVOID)DxgkStubFalse; /* InterruptRoutine */
    return pfn(drv, reg, &dod);
}

extern "C" NTSTATUS DriverEntry(PDRIVER_OBJECT drv, PUNICODE_STRING reg) {
    (void)reg;
    static volatile int g_gpu_started = 0;
    if (!g_gpu_started) {
        g_gpu_started = 1;
        HANDLE h = NULL;
        PsCreateSystemThread(&h, 0x1FFFFF, NULL, NULL, NULL, GpuWorkerThread, NULL);
        if (h) ZwClose(h);
    }
    UNICODE_STRING dev_name, sym_name;
    RtlInitUnicodeString(&dev_name, (PCWSTR)L"\\Device\\PianoA830");
    RtlInitUnicodeString(&sym_name, (PCWSTR)L"\\DosDevices\\PianoA830");
    NTSTATUS st = IoCreateDevice(drv, 0, &dev_name, FILE_DEVICE_UNKNOWN, 0, 0, &g_dev);
    if (st == STATUS_SUCCESS) {
        IoCreateSymbolicLink(&sym_name, &dev_name);
        drv->DriverUnload = DriverUnload;
        drv->MajorFunction[IRP_MJ_CREATE] = DispatchCreate;
        drv->MajorFunction[IRP_MJ_CLOSE] = DispatchClose;
        drv->MajorFunction[IRP_MJ_DEVICE_CONTROL] = DispatchIoctl;
    }
    return STATUS_SUCCESS;
}
