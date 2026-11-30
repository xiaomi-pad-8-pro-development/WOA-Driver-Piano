#pragma once
typedef int IOReturn;
typedef int kern_return_t;
#ifdef __cplusplus
static constexpr IOReturn
    kIOReturnSuccess = 0,
    kIOReturnError = -1,
    kIOReturnNoMemory = -2,
    kIOReturnNoResources = -3,
    kIOReturnBadArgument = -4,
    kIOReturnUnsupported = -5,
    kIOReturnBusy = -6,
    kIOReturnTimeout = -7,
    kIOReturnNotReady = -8,
    kIOReturnIOError = -9,
    kIOReturnNotPrivileged = -10,
    kIOReturnNotOpen = -11,
    kIOReturnAborted = -12,
    kIOReturnExclusiveAccess = -13,
    kIOReturnDeviceError = -14,
    kIOReturnInternalError = -15,
    kIOReturnNotResponding = -16,
    kIOReturnOffline = -17,
    kIOReturnNotFound = -18,
    kIOReturnInvalid = -19,
    kIOReturnNotAttached = -20;
static constexpr kern_return_t
    KERN_SUCCESS = 0,
    KERN_PROTECTION_FAILURE = 2,
    KERN_FAILURE = 5;
#else
enum {
    kIOReturnSuccess = 0,
    kIOReturnError = -1,
    kIOReturnNoMemory = -2,
    kIOReturnNoResources = -3,
    kIOReturnBadArgument = -4,
    kIOReturnUnsupported = -5,
    kIOReturnBusy = -6,
    kIOReturnTimeout = -7,
    kIOReturnNotReady = -8,
    kIOReturnIOError = -9,
    kIOReturnNotPrivileged = -10,
    kIOReturnNotOpen = -11,
    kIOReturnAborted = -12,
    kIOReturnExclusiveAccess = -13,
    kIOReturnDeviceError = -14,
    kIOReturnInternalError = -15,
    kIOReturnNotResponding = -16,
    kIOReturnOffline = -17,
    kIOReturnNotFound = -18,
    kIOReturnInvalid = -19,
    kIOReturnNotAttached = -20,
    KERN_SUCCESS = 0,
    KERN_PROTECTION_FAILURE = 2,
    KERN_FAILURE = 5,
};
#endif
