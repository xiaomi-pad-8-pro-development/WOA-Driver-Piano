/* SPDX-License-Identifier: MIT
 * Minimal PnP KMDOD (Display-Only Driver) for Qualcomm Adreno 830 on Xiaomi Pad 8 Pro (Piano).
 * Enumerates Root\PianoA830 under Device Manager -> Display adapters.
 */
#include <stdint.h>
#include <stddef.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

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

#define NTAPI __stdcall
#define STATUS_SUCCESS ((NTSTATUS)0x00000000L)
#define STATUS_UNSUCCESSFUL ((NTSTATUS)0xC0000001L)
#define STATUS_NOT_SUPPORTED ((NTSTATUS)0xC00000BBL)
#define STATUS_INSUFFICIENT_RESOURCES ((NTSTATUS)0xC000009AL)
#define STATUS_MONITOR_NO_MORE_DESCRIPTOR_DATA ((NTSTATUS)0xC01D0004L)
#define OBJ_CASE_INSENSITIVE 0x40L
#define OBJ_KERNEL_HANDLE 0x200L
#define GENERIC_WRITE 0x40000000L
#define SYNCHRONIZE 0x00100000L

typedef struct _UNICODE_STRING { USHORT Length; USHORT MaximumLength; USHORT *Buffer; } UNICODE_STRING, *PUNICODE_STRING;
typedef struct _OBJECT_ATTRIBUTES {
    ULONG Length; HANDLE RootDirectory; PUNICODE_STRING ObjectName;
    ULONG Attributes; PVOID SecurityDescriptor; PVOID SecurityQualityOfService;
} OBJECT_ATTRIBUTES, *POBJECT_ATTRIBUTES;
typedef struct _IO_STATUS_BLOCK { union { NTSTATUS Status; PVOID Pointer; }; uintptr_t Information; } IO_STATUS_BLOCK, *PIO_STATUS_BLOCK;
typedef union _LARGE_INTEGER { LONGLONG QuadPart; } LARGE_INTEGER, *PLARGE_INTEGER;
typedef struct _KEVENT { uint8_t opaque[32]; } KEVENT, *PKEVENT;
typedef struct _DEVICE_OBJECT *PDEVICE_OBJECT;
typedef struct _DRIVER_OBJECT *PDRIVER_OBJECT;
typedef struct _IRP *PIRP;

__declspec(dllimport) void NTAPI RtlInitUnicodeString(PUNICODE_STRING, PCWSTR);
__declspec(dllimport) void NTAPI KeInitializeEvent(PKEVENT, ULONG, UCHAR);
__declspec(dllimport) NTSTATUS NTAPI KeWaitForSingleObject(PVOID, ULONG, ULONG, UCHAR, PLARGE_INTEGER);
__declspec(dllimport) NTSTATUS NTAPI IoGetDeviceObjectPointer(PUNICODE_STRING, ULONG, PVOID *, PDEVICE_OBJECT *);
__declspec(dllimport) PIRP NTAPI IoBuildDeviceIoControlRequest(ULONG, PDEVICE_OBJECT, PVOID, ULONG, PVOID, ULONG, UCHAR, PKEVENT, PIO_STATUS_BLOCK);
__declspec(dllimport) NTSTATUS NTAPI IofCallDriver(PDEVICE_OBJECT, PIRP);
__declspec(dllimport) void NTAPI ObfDereferenceObject(PVOID);
__declspec(dllimport) NTSTATUS NTAPI ZwCreateFile(HANDLE *, ULONG, POBJECT_ATTRIBUTES, PIO_STATUS_BLOCK, PLARGE_INTEGER, ULONG, ULONG, ULONG, ULONG, PVOID, ULONG);
__declspec(dllimport) NTSTATUS NTAPI ZwWriteFile(HANDLE, HANDLE, PVOID, PVOID, PIO_STATUS_BLOCK, PVOID, ULONG, PLARGE_INTEGER, ULONG *);
__declspec(dllimport) NTSTATUS NTAPI ZwClose(HANDLE);
void *memset(void *dst, int c, size_t n) {
    unsigned char *p = (unsigned char *)dst;
    while (n--) *p++ = (unsigned char)c;
    return dst;
}
}

static void disp_log(const char *fmt, ...) {
    char buf[256];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf) - 3, fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if (n > (int)sizeof(buf) - 3) n = (int)sizeof(buf) - 3;
    buf[n++] = '\r';
    buf[n++] = '\n';
    buf[n] = '\0';

    UNICODE_STRING path; OBJECT_ATTRIBUTES oa; IO_STATUS_BLOCK iosb; HANDLE h = NULL;
    RtlInitUnicodeString(&path, (PCWSTR)L"\\??\\C:\\PianoA830Display.log");
    memset(&oa, 0, sizeof(oa));
    oa.Length = sizeof(oa); oa.ObjectName = &path; oa.Attributes = OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE;
    if (ZwCreateFile(&h, 0x40000004u /* FILE_APPEND_DATA | SYNCHRONIZE */, &oa, &iosb, NULL, 0x80, 7, 3, 0x20, NULL, 0) == STATUS_SUCCESS && h) {
        ZwWriteFile(h, NULL, NULL, NULL, &iosb, buf, (ULONG)n, NULL, NULL);
        ZwClose(h);
    }
}

struct PIANO_DISP_CTX {
    ULONG magic;
};
static PIANO_DISP_CTX g_ctx = { 0x5049414Eu };
extern "C" const void * volatile g_reloc_anchor = (const void *)&g_ctx;

static NTSTATUS NTAPI DdiAddDevice(PDEVICE_OBJECT pdo, PVOID *ctx) {
    (void)pdo;
    disp_log("DdiAddDevice pdo=%p ctx=%p", pdo, ctx);
    if (!ctx) return 0xC000000DL;
    *ctx = &g_ctx;
    return STATUS_SUCCESS;
}

static NTSTATUS NTAPI DdiStartDevice(PVOID ctx, PVOID start_info, PVOID dxg_iface, ULONG *num_sources, ULONG *num_children) {
    (void)ctx; (void)start_info; (void)dxg_iface;
    disp_log("DdiStartDevice ctx=%p", ctx);
    if (num_sources) *num_sources = 1;
    if (num_children) *num_children = 1;
    return STATUS_SUCCESS;
}

static NTSTATUS NTAPI DdiStopDevice(PVOID ctx) {
    (void)ctx;
    disp_log("DdiStopDevice");
    return STATUS_SUCCESS;
}

static void NTAPI DdiResetDevice(PVOID ctx) {
    (void)ctx;
}

static NTSTATUS NTAPI DdiRemoveDevice(PVOID ctx) {
    (void)ctx;
    disp_log("DdiRemoveDevice");
    return STATUS_SUCCESS;
}

static void NTAPI DdiUnload(void) {
    disp_log("DdiUnload");
}

struct DXGK_CHILD_DESCRIPTOR_COMPAT {
    ULONG ChildDeviceType;      /* 1 = TypeVideoOutput */
    ULONG InterfaceTechnology;  /* 0 = D3DKMDT_VOT_OTHER */
    ULONG HpdAwareness;         /* 1 = HpdAwarenessAlwaysConnected */
    ULONG MonitorOrientation;   /* 0 */
    UCHAR SupportsSdtvModes;
    UCHAR Pad[3];
    ULONG AcpiUid;
    ULONG ChildUid;
};

static NTSTATUS NTAPI DdiQueryChildRelations(PVOID ctx, DXGK_CHILD_DESCRIPTOR_COMPAT *rel, ULONG size) {
    (void)ctx;
    disp_log("DdiQueryChildRelations size=%lu", size);
    if (!rel || size < sizeof(DXGK_CHILD_DESCRIPTOR_COMPAT)) return 0xC000000DL;
    memset(rel, 0, size);
    rel[0].ChildDeviceType = 1;
    rel[0].InterfaceTechnology = 0;
    rel[0].HpdAwareness = 1;
    rel[0].AcpiUid = 0;
    rel[0].ChildUid = 0x100;
    return STATUS_SUCCESS;
}

struct DXGK_CHILD_STATUS_COMPAT {
    ULONG Type;      /* 1 = StatusConnection */
    ULONG ChildUid;
    union {
        struct { UCHAR Connected; UCHAR Pad[3]; } HotPlug;
        ULONG Raw[4];
    };
};

static NTSTATUS NTAPI DdiQueryChildStatus(PVOID ctx, DXGK_CHILD_STATUS_COMPAT *st, UCHAR non_destructive) {
    (void)ctx; (void)non_destructive;
    if (!st) return 0xC000000DL;
    disp_log("DdiQueryChildStatus type=%lu uid=0x%lx", st->Type, st->ChildUid);
    if (st->Type == 1) st->HotPlug.Connected = 0;
    return STATUS_SUCCESS;
}

static NTSTATUS NTAPI DdiQueryDeviceDescriptor(PVOID ctx, ULONG child_uid, PVOID desc) {
    (void)ctx; (void)child_uid; (void)desc;
    return STATUS_MONITOR_NO_MORE_DESCRIPTOR_DATA;
}

static NTSTATUS NTAPI DdiSetPowerState(PVOID ctx, ULONG dev_uid, ULONG power_state, ULONG action) {
    (void)ctx; (void)dev_uid; (void)power_state; (void)action;
    return STATUS_SUCCESS;
}

struct DXGKARG_QUERYADAPTERINFO_COMPAT {
    ULONG Type;
    ULONG Pad0;
    PVOID pInputData;
    ULONG InputDataSize;
    ULONG Pad1;
    PVOID pOutputData;
    ULONG OutputDataSize;
    ULONG Flags;
};

static NTSTATUS NTAPI DdiQueryAdapterInfo(PVOID ctx, const DXGKARG_QUERYADAPTERINFO_COMPAT *info) {
    (void)ctx;
    if (!info) return 0xC000000DL;
    disp_log("DdiQueryAdapterInfo type=%lu out_sz=%lu", info->Type, info->OutputDataSize);
    if (info->pOutputData && info->OutputDataSize) {
        memset(info->pOutputData, 0, info->OutputDataSize);
    }
    if (info->Type == 1 /* DXGKQAITYPE_DRIVERCAPS */) {
        return STATUS_SUCCESS;
    }
    return STATUS_NOT_SUPPORTED;
}

static NTSTATUS NTAPI DdiQueryInterface(PVOID ctx, PVOID qi) {
    (void)ctx; (void)qi;
    return STATUS_NOT_SUPPORTED;
}

static NTSTATUS NTAPI DdiGetChildContainerId(PVOID ctx, ULONG uid, PVOID cid) {
    (void)ctx; (void)uid; (void)cid;
    return STATUS_NOT_SUPPORTED;
}

static NTSTATUS NTAPI DdiStubOk(PVOID a, ...) { (void)a; return STATUS_SUCCESS; }
static NTSTATUS NTAPI DdiGetScanLine(PVOID ctx, PVOID arg) {
    (void)ctx;
    if (arg) {
        ULONG *p = (ULONG *)arg;
        p[1] = 1; /* InVerticalBlank = TRUE */
        p[2] = 0; /* ScanLine = 0 */
    }
    return STATUS_SUCCESS;
}

struct KMDDOD_INITIALIZATION_DATA {
    ULONG Version;
    ULONG Pad;
    PVOID DxgkDdiAddDevice;
    PVOID DxgkDdiStartDevice;
    PVOID DxgkDdiStopDevice;
    PVOID DxgkDdiResetDevice;
    PVOID DxgkDdiRemoveDevice;
    PVOID DxgkDdiDispatchIoRequest;
    PVOID DxgkDdiInterruptRoutine;
    PVOID DxgkDdiDpcRoutine;
    PVOID DxgkDdiQueryChildRelations;
    PVOID DxgkDdiQueryChildStatus;
    PVOID DxgkDdiQueryDeviceDescriptor;
    PVOID DxgkDdiSetPowerState;
    PVOID DxgkDdiNotifyAcpiEvent;
    PVOID DxgkDdiResetFromTimeout;
    PVOID DxgkDdiRestartFromTimeout;
    PVOID DxgkDdiEscape;
    PVOID DxgkDdiCollectDbgInfo;
    PVOID DxgkDdiQueryInterface;
    PVOID DxgkDdiControlEtwLogging;
    PVOID DxgkDdiQueryAdapterInfo;
    PVOID DxgkDdiSetPalette;
    PVOID DxgkDdiSetPointerPosition;
    PVOID DxgkDdiSetPointerShape;
    PVOID DxgkDdiIsSupportedVidPn;
    PVOID DxgkDdiRecommendFunctionalVidPn;
    PVOID DxgkDdiEnumVidPnCofuncModality;
    PVOID DxgkDdiSetVidPnSourceAddress;
    PVOID DxgkDdiSetVidPnSourceVisibility;
    PVOID DxgkDdiCommitVidPn;
    PVOID DxgkDdiUpdateActiveVidPnPresentPath;
    PVOID DxgkDdiRecommendMonitorModes;
    PVOID DxgkDdiGetScanLine;
    PVOID DxgkDdiQueryVidPnHWCapability;
    PVOID DxgkDdiPresentDisplayOnly;
    PVOID DxgkDdiStopDeviceAndReleasePostDisplayOwnership;
    PVOID DxgkDdiSystemDisplayEnable;
    PVOID DxgkDdiSystemDisplayWrite;
    PVOID DxgkDdiGetChildContainerId;
    PVOID DxgkDdiControlInterrupt;
    PVOID DxgkDdiSetPowerComponentFState;
    PVOID DxgkDdiPowerRuntimeControlRequest;
};

extern "C" NTSTATUS DriverEntry(PDRIVER_OBJECT drv, PUNICODE_STRING reg) {
    if (!g_reloc_anchor) return STATUS_UNSUCCESSFUL;
    disp_log("PianoA830Display DriverEntry");
    UNICODE_STRING dxg_name;
    RtlInitUnicodeString(&dxg_name, (PCWSTR)L"\\Device\\DxgKrnl");
    PVOID file_obj = NULL;
    PDEVICE_OBJECT dxg_dev = NULL;
    NTSTATUS st = IoGetDeviceObjectPointer(&dxg_name, 0x1F01FFu, &file_obj, &dxg_dev);
    if (st != STATUS_SUCCESS || !dxg_dev) {
        disp_log("IoGetDeviceObjectPointer DxgKrnl failed 0x%lx", st);
        return st ? st : STATUS_UNSUCCESSFUL;
    }

    typedef NTSTATUS (NTAPI *PFN_DxgkInitDod)(PDRIVER_OBJECT, PUNICODE_STRING, KMDDOD_INITIALIZATION_DATA *);
    PFN_DxgkInitDod pfn = NULL;
    KEVENT evt; KeInitializeEvent(&evt, 0, 0);
    IO_STATUS_BLOCK iosb = {};
    PIRP irp = IoBuildDeviceIoControlRequest(0x23004Bu, dxg_dev, NULL, 0, &pfn, sizeof(pfn), 1, &evt, &iosb);
    if (!irp) { ObfDereferenceObject(file_obj); return STATUS_INSUFFICIENT_RESOURCES; }
    st = IofCallDriver(dxg_dev, irp);
    if (st == 0x103) {
        KeWaitForSingleObject(&evt, 0, 0, 0, NULL);
        st = iosb.Status;
    }
    ObfDereferenceObject(file_obj);
    if (st != STATUS_SUCCESS || !pfn) {
        disp_log("0x23004B failed st=0x%lx pfn=%p", st, pfn);
        return st ? st : STATUS_UNSUCCESSFUL;
    }

    KMDDOD_INITIALIZATION_DATA dod = {};
    dod.Version = 0x4002u;
    dod.DxgkDdiAddDevice = (PVOID)DdiAddDevice;
    dod.DxgkDdiStartDevice = (PVOID)DdiStartDevice;
    dod.DxgkDdiStopDevice = (PVOID)DdiStopDevice;
    dod.DxgkDdiResetDevice = (PVOID)DdiResetDevice;
    dod.DxgkDdiRemoveDevice = (PVOID)DdiRemoveDevice;
    dod.DxgkDdiQueryChildRelations = (PVOID)DdiQueryChildRelations;
    dod.DxgkDdiQueryChildStatus = (PVOID)DdiQueryChildStatus;
    dod.DxgkDdiQueryDeviceDescriptor = (PVOID)DdiQueryDeviceDescriptor;
    dod.DxgkDdiSetPowerState = (PVOID)DdiSetPowerState;
    dod.DxgkDdiQueryInterface = (PVOID)DdiQueryInterface;
    dod.DxgkDdiControlEtwLogging = (PVOID)DdiStubOk;
    dod.DxgkDdiQueryAdapterInfo = (PVOID)DdiQueryAdapterInfo;
    dod.DxgkDdiIsSupportedVidPn = (PVOID)DdiStubOk;
    dod.DxgkDdiRecommendFunctionalVidPn = (PVOID)DdiStubOk;
    dod.DxgkDdiEnumVidPnCofuncModality = (PVOID)DdiStubOk;
    dod.DxgkDdiSetVidPnSourceAddress = (PVOID)DdiStubOk;
    dod.DxgkDdiSetVidPnSourceVisibility = (PVOID)DdiStubOk;
    dod.DxgkDdiCommitVidPn = (PVOID)DdiStubOk;
    dod.DxgkDdiUpdateActiveVidPnPresentPath = (PVOID)DdiStubOk;
    dod.DxgkDdiRecommendMonitorModes = (PVOID)DdiStubOk;
    dod.DxgkDdiGetScanLine = (PVOID)DdiGetScanLine;
    dod.DxgkDdiQueryVidPnHWCapability = (PVOID)DdiStubOk;
    dod.DxgkDdiPresentDisplayOnly = (PVOID)DdiStubOk;
    dod.DxgkDdiStopDeviceAndReleasePostDisplayOwnership = (PVOID)DdiStubOk;
    dod.DxgkDdiSystemDisplayEnable = (PVOID)DdiStubOk;
    dod.DxgkDdiSystemDisplayWrite = (PVOID)DdiStubOk;
    dod.DxgkDdiGetChildContainerId = (PVOID)DdiGetChildContainerId;
    dod.DxgkDdiSetPowerComponentFState = (PVOID)DdiStubOk;

    st = pfn(drv, reg, &dod);
    disp_log("DxgkInitializeDisplayOnlyDriver -> 0x%lx", st);
    (void)DdiUnload;
    return st;
}
