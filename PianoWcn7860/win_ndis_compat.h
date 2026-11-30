#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#include "../touch_drv/win_kcompat.h"

typedef int NDIS_STATUS;
typedef PVOID NDIS_HANDLE, *PNDIS_HANDLE;
typedef ULONG NDIS_OID;
typedef uint64_t ULONG64;
typedef unsigned int UINT;

#define NDIS_STATUS_SUCCESS             ((NDIS_STATUS)0x00000000L)
#define NDIS_STATUS_PENDING             ((NDIS_STATUS)0x00000103L)
#define NDIS_STATUS_FAILURE             ((NDIS_STATUS)0xC0000001L)
#define NDIS_STATUS_NOT_SUPPORTED       ((NDIS_STATUS)0xC00000BBL)
#define NDIS_STATUS_INVALID_LENGTH      ((NDIS_STATUS)0xC0010014L)
#define NDIS_STATUS_BUFFER_TOO_SHORT    ((NDIS_STATUS)0xC0010016L)
#define NDIS_STATUS_INVALID_OID         ((NDIS_STATUS)0xC0010017L)
#define NDIS_STATUS_LINK_STATE          ((NDIS_STATUS)0x40010017L)

#define NDIS_OBJECT_TYPE_DEFAULT                                0x80
#define NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES 0x81
#define NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_GENERAL_ATTRIBUTES      0x83
#define NDIS_OBJECT_TYPE_MINIPORT_DRIVER_CHARACTERISTICS        0x8A
#define NDIS_OBJECT_TYPE_DEVICE_OBJECT_ATTRIBUTES               0x8C

typedef struct _NDIS_OBJECT_HEADER {
    UCHAR  Type;
    UCHAR  Revision;
    USHORT Size;
} NDIS_OBJECT_HEADER, *PNDIS_OBJECT_HEADER;

typedef struct _NDIS_MINIPORT_DRIVER_CHARACTERISTICS {
    NDIS_OBJECT_HEADER Header;
    UCHAR   MajorNdisVersion;
    UCHAR   MinorNdisVersion;
    UCHAR   MajorDriverVersion;
    UCHAR   MinorDriverVersion;
    ULONG   Flags;
    PVOID   SetOptionsHandler;
    PVOID   InitializeHandlerEx;
    PVOID   HaltHandlerEx;
    PVOID   UnloadHandler;
    PVOID   PauseHandler;
    PVOID   RestartHandler;
    PVOID   OidRequestHandler;
    PVOID   SendNetBufferListsHandler;
    PVOID   ReturnNetBufferListsHandler;
    PVOID   CancelSendHandler;
    PVOID   CheckForHangHandlerEx;
    PVOID   ResetHandlerEx;
    PVOID   DevicePnPEventNotifyHandler;
    PVOID   ShutdownHandlerEx;
    PVOID   CancelOidRequestHandler;
    PVOID   DirectOidRequestHandler;
    PVOID   CancelDirectOidRequestHandler;
} NDIS_MINIPORT_DRIVER_CHARACTERISTICS, *PNDIS_MINIPORT_DRIVER_CHARACTERISTICS;

typedef struct _NDIS_MINIPORT_INIT_PARAMETERS {
    NDIS_OBJECT_HEADER Header;
    ULONG  Flags;
    PVOID  AllocatedResources;
    PVOID  IMDeviceInstanceContext;
    PVOID  MiniportAddDeviceContext;
    ULONG  IfIndex;
    PVOID  NetLuid;
    PVOID  MiniportDmaDescription;
    PVOID  PauseFunctions;
} NDIS_MINIPORT_INIT_PARAMETERS, *PNDIS_MINIPORT_INIT_PARAMETERS;

typedef struct _NDIS_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES {
    NDIS_OBJECT_HEADER Header;
    NDIS_HANDLE MiniportAdapterContext;
    ULONG  AttributeFlags;
    ULONG  CheckForHangTimeInSeconds;
    ULONG  InterfaceType;
} NDIS_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES;

typedef struct _NDIS_PM_CAPABILITIES {
    NDIS_OBJECT_HEADER Header;
    ULONG Flags;
    ULONG SupportedWoLPacketPatterns;
    ULONG NumTotalWoLPatterns;
    ULONG MaxWoLPatternSize;
    ULONG MaxWoLPatternOffset;
    ULONG MaxWoLPacketSaveBuffer;
    ULONG SupportedProtocolOffloads;
    ULONG NumArpOffloadIPv4Addresses;
    ULONG NumNSOffloadIPv6Addresses;
    int   MinMagicPacketWakeUp;
    int   MinPatternWakeUp;
    int   MinLinkChangeWakeUp;
    ULONG SupportedWakeUpEvents;
    ULONG MediaSpecificWakeUpEvents;
} NDIS_PM_CAPABILITIES;

typedef struct _NDIS_RECEIVE_SCALE_CAPABILITIES {
    NDIS_OBJECT_HEADER Header;
    ULONG CapabilitiesFlags;
    ULONG NumberOfInterruptMessages;
    ULONG NumberOfReceiveQueues;
} NDIS_RECEIVE_SCALE_CAPABILITIES;

typedef struct _NDIS_MINIPORT_ADAPTER_GENERAL_ATTRIBUTES {
    NDIS_OBJECT_HEADER Header;
    ULONG   Flags;
    int     MediaType;             /* 0 = NdisMedium802_3 */
    int     PhysicalMediumType;    /* 9 = NdisPhysicalMediumNative802_11, 14 = NdisPhysicalMedium802_3 */
    ULONG   MtuSize;
    ULONG64 MaxXmitLinkSpeed;
    ULONG64 XmitLinkSpeed;
    ULONG64 MaxRcvLinkSpeed;
    ULONG64 RcvLinkSpeed;
    int     MediaConnectState;     /* 0 = Unknown, 1 = Connected, 2 = Disconnected */
    int     MediaDuplexState;      /* 2 = Full */
    ULONG   LookaheadSize;
    PVOID   PowerManagementCapabilities;
    ULONG   MacOptions;
    ULONG   SupportedPacketFilters;
    ULONG   MaxMulticastListSize;
    USHORT  MacAddressLength;
    UCHAR   PermanentMacAddress[32];
    UCHAR   CurrentMacAddress[32];
    PVOID   RecvScaleCapabilities;
    int     AccessType;            /* 2 = NET_IF_ACCESS_BROADCAST */
    int     DirectionType;         /* 0 = NET_IF_DIRECTION_SENDRECEIVE */
    int     ConnectionType;        /* 1 = NET_IF_CONNECTION_DEDICATED */
    ULONG   IfType;                /* 6 = IF_TYPE_ETHERNET_CSMACD, 71 = IEEE80211 */
    BOOLEAN IfConnectorPresent;
    ULONG   SupportedStatistics;
    ULONG   SupportedPauseFunctions;
    ULONG   DataBackFillSize;
    ULONG   ContextBackFillSize;
    PVOID   SupportedOidList;
    ULONG   SupportedOidListLength;
    ULONG   AutoNegotiationFlags;
    PVOID   PowerManagementCapabilitiesEx;
} NDIS_MINIPORT_ADAPTER_GENERAL_ATTRIBUTES;

typedef union _NDIS_MINIPORT_ADAPTER_ATTRIBUTES {
    NDIS_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES RegistrationAttributes;
    NDIS_MINIPORT_ADAPTER_GENERAL_ATTRIBUTES      GeneralAttributes;
} NDIS_MINIPORT_ADAPTER_ATTRIBUTES, *PNDIS_MINIPORT_ADAPTER_ATTRIBUTES;

typedef struct _NDIS_DEVICE_OBJECT_ATTRIBUTES {
    NDIS_OBJECT_HEADER Header;
    PUNICODE_STRING DeviceName;
    PUNICODE_STRING SymbolicName;
    PDRIVER_DISPATCH *MajorFunctions;
    ULONG ExtensionSize;
    PVOID DefaultSDDLString;
    PVOID DeviceClassGuid;
} NDIS_DEVICE_OBJECT_ATTRIBUTES, *PNDIS_DEVICE_OBJECT_ATTRIBUTES;

typedef struct _NDIS_OID_REQUEST {
    NDIS_OBJECT_HEADER Header;
    int    RequestType; /* 0 = QueryInformation, 1 = SetInformation */
    ULONG  PortNumber;
    UINT   Timeout;
    PVOID  RequestId;
    NDIS_HANDLE RequestHandle;
    union {
        struct {
            NDIS_OID Oid;
            PVOID    InformationBuffer;
            UINT     InformationBufferLength;
            UINT     BytesWritten;
            UINT     BytesNeeded;
        } QUERY_INFORMATION;
        struct {
            NDIS_OID Oid;
            PVOID    InformationBuffer;
            UINT     InformationBufferLength;
            UINT     BytesRead;
            UINT     BytesNeeded;
        } SET_INFORMATION;
    } DATA;
} NDIS_OID_REQUEST, *PNDIS_OID_REQUEST;

typedef struct _NDIS_LINK_STATE {
    NDIS_OBJECT_HEADER Header;
    int     MediaConnectState;
    int     MediaDuplexState;
    ULONG64 XmitLinkSpeed;
    ULONG64 RcvLinkSpeed;
    int     PauseFunctions;
    ULONG   AutoNegotiationFlags;
} NDIS_LINK_STATE;

typedef struct _NDIS_STATUS_INDICATION {
    NDIS_OBJECT_HEADER Header;
    NDIS_HANDLE SourceHandle;
    ULONG       PortNumber;
    NDIS_STATUS StatusCode;
    ULONG       Flags;
    NDIS_HANDLE DestinationHandle;
    PVOID       RequestId;
    PVOID       StatusBuffer;
    ULONG       StatusBufferSize;
} NDIS_STATUS_INDICATION, *PNDIS_STATUS_INDICATION;

__declspec(dllimport) NDIS_STATUS NdisMRegisterMiniportDriver(
    PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath,
    NDIS_HANDLE MiniportDriverContext,
    PNDIS_MINIPORT_DRIVER_CHARACTERISTICS MiniportDriverCharacteristics,
    PNDIS_HANDLE NdisMiniportDriverHandle);
__declspec(dllimport) void NdisMDeregisterMiniportDriver(NDIS_HANDLE NdisMiniportDriverHandle);
__declspec(dllimport) NDIS_STATUS NdisMSetMiniportAttributes(
    NDIS_HANDLE NdisMiniportHandle, PNDIS_MINIPORT_ADAPTER_ATTRIBUTES MiniportAttributes);
__declspec(dllimport) void NdisMIndicateStatusEx(
    NDIS_HANDLE MiniportAdapterHandle, PNDIS_STATUS_INDICATION StatusIndication);
__declspec(dllimport) void NdisMSendNetBufferListsComplete(
    NDIS_HANDLE MiniportAdapterHandle, PVOID NetBufferLists, ULONG SendCompleteFlags);
__declspec(dllimport) NDIS_STATUS NdisRegisterDeviceEx(
    NDIS_HANDLE NdisHandle, PNDIS_DEVICE_OBJECT_ATTRIBUTES DeviceObjectAttributes,
    PDEVICE_OBJECT *pDeviceObject, PNDIS_HANDLE NdisDeviceHandle);
__declspec(dllimport) void NdisDeregisterDeviceEx(NDIS_HANDLE NdisDeviceHandle);

#ifdef __cplusplus
}
#endif
