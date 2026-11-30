#include "win_ndis_compat.h"
#include "nw_abi.h"

extern "C" {
void *k_memset(void *dst, int c, size_t n);
void *k_memcpy(void *dst, const void *src, size_t n);
}

static NDIS_HANDLE g_ndis_driver = NULL;
static NDIS_HANDLE g_ndis_adapter = NULL;
static NDIS_HANDLE g_ndis_ctrl_dev = NULL;
static PDEVICE_OBJECT g_ndis_ctrl_obj = NULL;
static ULONG g_pkt_filter = 0;

static const NDIS_OID g_supported_oids[] = {
    0x00010101u, /* OID_GEN_SUPPORTED_LIST */
    0x00010102u, /* OID_GEN_HARDWARE_STATUS */
    0x00010103u, /* OID_GEN_MEDIA_SUPPORTED */
    0x00010104u, /* OID_GEN_MEDIA_IN_USE */
    0x00010105u, /* OID_GEN_MAXIMUM_LOOKAHEAD */
    0x00010106u, /* OID_GEN_MAXIMUM_FRAME_SIZE */
    0x00010107u, /* OID_GEN_LINK_SPEED */
    0x00010108u, /* OID_GEN_TRANSMIT_BUFFER_SPACE */
    0x00010109u, /* OID_GEN_RECEIVE_BUFFER_SPACE */
    0x0001010Au, /* OID_GEN_TRANSMIT_BLOCK_SIZE */
    0x0001010Bu, /* OID_GEN_RECEIVE_BLOCK_SIZE */
    0x0001010Cu, /* OID_GEN_VENDOR_ID */
    0x0001010Du, /* OID_GEN_VENDOR_DESCRIPTION */
    0x0001010Eu, /* OID_GEN_CURRENT_PACKET_FILTER */
    0x0001010Fu, /* OID_GEN_CURRENT_LOOKAHEAD */
    0x00010111u, /* OID_GEN_MAXIMUM_TOTAL_SIZE */
    0x00010113u, /* OID_GEN_MAC_OPTIONS */
    0x00010114u, /* OID_GEN_MEDIA_CONNECT_STATUS */
    0x00010116u, /* OID_GEN_VENDOR_DRIVER_VERSION */
    0x00010202u, /* OID_GEN_PHYSICAL_MEDIUM */
    0x00010207u, /* OID_GEN_LINK_STATE */
    0x00010213u, /* OID_GEN_PHYSICAL_MEDIUM_EX */
    0x00020106u, /* OID_GEN_STATISTICS */
    0x01010101u, /* OID_802_3_PERMANENT_ADDRESS */
    0x01010102u, /* OID_802_3_CURRENT_ADDRESS */
    0x01010103u, /* OID_802_3_MULTICAST_LIST */
    0x01010104u, /* OID_802_3_MAXIMUM_LIST_SIZE */
};

static NDIS_STATUS MpInitializeEx(NDIS_HANDLE MiniportAdapterHandle, NDIS_HANDLE MiniportDriverContext,
                                  PNDIS_MINIPORT_INIT_PARAMETERS MiniportInitParameters) {
    (void)MiniportDriverContext;
    (void)MiniportInitParameters;
    g_ndis_adapter = MiniportAdapterHandle;

    NDIS_MINIPORT_ADAPTER_ATTRIBUTES reg = {};
    reg.RegistrationAttributes.Header.Type = NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_REGISTRATION_ATTRIBUTES;
    reg.RegistrationAttributes.Header.Revision = 1;
    reg.RegistrationAttributes.Header.Size = sizeof(reg.RegistrationAttributes);
    reg.RegistrationAttributes.MiniportAdapterContext = (NDIS_HANDLE)(uintptr_t)0x5049414E;
    reg.RegistrationAttributes.AttributeFlags = 0x00000004u; /* NDIS_MINIPORT_ATTRIBUTES_NDIS_WDM */
    reg.RegistrationAttributes.CheckForHangTimeInSeconds = 4;
    reg.RegistrationAttributes.InterfaceType = 0; /* NdisInterfaceInternal */
    NDIS_STATUS st = NdisMSetMiniportAttributes(MiniportAdapterHandle, &reg);
    if (st != NDIS_STATUS_SUCCESS) return st;

    struct nw_wifi_status wst = {};
    nw_wifi_status_get(&wst);
    UCHAR mac[6] = { 0x02, 0x50, 0x49, 0x41, 0x4E, 0x4F };
    if (wst.mac[0] || wst.mac[1] || wst.mac[2]) k_memcpy(mac, wst.mac, 6);

    NDIS_MINIPORT_ADAPTER_ATTRIBUTES gen = {};
    gen.GeneralAttributes.Header.Type = NDIS_OBJECT_TYPE_MINIPORT_ADAPTER_GENERAL_ATTRIBUTES;
    gen.GeneralAttributes.Header.Revision = 2;
    gen.GeneralAttributes.Header.Size = sizeof(gen.GeneralAttributes);
    gen.GeneralAttributes.MediaType = 0; /* NdisMedium802_3 */
    gen.GeneralAttributes.PhysicalMediumType = 9; /* NdisPhysicalMediumNative802_11 */
    gen.GeneralAttributes.MtuSize = 1500;
    gen.GeneralAttributes.MaxXmitLinkSpeed = 866000000ULL;
    gen.GeneralAttributes.XmitLinkSpeed = 866000000ULL;
    gen.GeneralAttributes.MaxRcvLinkSpeed = 866000000ULL;
    gen.GeneralAttributes.RcvLinkSpeed = 866000000ULL;
    gen.GeneralAttributes.MediaConnectState = 1; /* MediaConnectStateConnected so TaskMgr shows adapter */
    gen.GeneralAttributes.MediaDuplexState = 2; /* MediaDuplexStateFull */
    gen.GeneralAttributes.LookaheadSize = 1500;
    gen.GeneralAttributes.MacOptions = 0x0000002Du;
    gen.GeneralAttributes.SupportedPacketFilters = 0x0000000Fu;
    gen.GeneralAttributes.MaxMulticastListSize = 32;
    gen.GeneralAttributes.MacAddressLength = 6;
    k_memcpy(gen.GeneralAttributes.PermanentMacAddress, mac, 6);
    k_memcpy(gen.GeneralAttributes.CurrentMacAddress, mac, 6);
    gen.GeneralAttributes.AccessType = 2;
    gen.GeneralAttributes.DirectionType = 0;
    gen.GeneralAttributes.ConnectionType = 1;
    gen.GeneralAttributes.IfType = 6; /* IF_TYPE_ETHERNET_CSMACD */
    gen.GeneralAttributes.IfConnectorPresent = 1;
    gen.GeneralAttributes.SupportedOidList = (PVOID)g_supported_oids;
    gen.GeneralAttributes.SupportedOidListLength = sizeof(g_supported_oids);
    return NdisMSetMiniportAttributes(MiniportAdapterHandle, &gen);
}

static void MpHaltEx(NDIS_HANDLE ctx, int action) {
    (void)ctx; (void)action;
    g_ndis_adapter = NULL;
}
static NDIS_STATUS MpPause(NDIS_HANDLE ctx, PVOID params) { (void)ctx; (void)params; return NDIS_STATUS_SUCCESS; }
static NDIS_STATUS MpRestart(NDIS_HANDLE ctx, PVOID params) { (void)ctx; (void)params; return NDIS_STATUS_SUCCESS; }
static void MpShutdownEx(NDIS_HANDLE ctx, int action) { (void)ctx; (void)action; }
static void MpCancelSend(NDIS_HANDLE ctx, PVOID cancel_id) { (void)ctx; (void)cancel_id; }
static void MpCancelOid(NDIS_HANDLE ctx, PVOID req_id) { (void)ctx; (void)req_id; }
static void MpReturnNbl(NDIS_HANDLE ctx, PVOID nbls, ULONG flags) { (void)ctx; (void)nbls; (void)flags; }

static void MpSendNbl(NDIS_HANDLE ctx, PVOID nbls, ULONG port, ULONG flags) {
    (void)ctx; (void)port; (void)flags;
    if (g_ndis_adapter && nbls) {
        NdisMSendNetBufferListsComplete(g_ndis_adapter, nbls, 0);
    }
}

static NDIS_STATUS MpOidRequest(NDIS_HANDLE ctx, PNDIS_OID_REQUEST req) {
    (void)ctx;
    if (req->RequestType == 1 /* Set */) {
        NDIS_OID oid = req->DATA.SET_INFORMATION.Oid;
        UINT len = req->DATA.SET_INFORMATION.InformationBufferLength;
        if (oid == 0x0001010Eu /* PACKET_FILTER */ && len >= 4) {
            g_pkt_filter = *(const ULONG *)req->DATA.SET_INFORMATION.InformationBuffer;
            req->DATA.SET_INFORMATION.BytesRead = 4;
            return NDIS_STATUS_SUCCESS;
        }
        if (oid == 0x0001010Fu || oid == 0x01010103u) {
            req->DATA.SET_INFORMATION.BytesRead = len;
            return NDIS_STATUS_SUCCESS;
        }
        return NDIS_STATUS_NOT_SUPPORTED;
    }

    NDIS_OID oid = req->DATA.QUERY_INFORMATION.Oid;
    PVOID buf = req->DATA.QUERY_INFORMATION.InformationBuffer;
    UINT len = req->DATA.QUERY_INFORMATION.InformationBufferLength;
    const void *src = NULL;
    UINT need = 0;
    ULONG u32 = 0;
    UCHAR mac[6] = { 0x02, 0x50, 0x49, 0x41, 0x4E, 0x4F };
    static const char desc[] = "Qualcomm WCN7860 Wi-Fi (PianoWcn7860)";
    NDIS_LINK_STATE ls = {};

    switch (oid) {
    case 0x00010101u: src = g_supported_oids; need = sizeof(g_supported_oids); break;
    case 0x00010102u: u32 = 0; src = &u32; need = 4; break; /* NdisHardwareStatusReady */
    case 0x00010103u:
    case 0x00010104u: u32 = 0; src = &u32; need = 4; break; /* NdisMedium802_3 */
    case 0x00010105u:
    case 0x00010106u:
    case 0x0001010Au:
    case 0x0001010Bu:
    case 0x0001010Fu: u32 = 1500; src = &u32; need = 4; break;
    case 0x00010111u: u32 = 1514; src = &u32; need = 4; break;
    case 0x00010107u: u32 = 8660000; src = &u32; need = 4; break; /* 100bps units */
    case 0x00010108u:
    case 0x00010109u: u32 = 65536; src = &u32; need = 4; break;
    case 0x0001010Cu: u32 = 0x17CB00u; src = &u32; need = 4; break;
    case 0x0001010Du: src = desc; need = sizeof(desc); break;
    case 0x0001010Eu: u32 = g_pkt_filter; src = &u32; need = 4; break;
    case 0x00010113u: u32 = 0x2Du; src = &u32; need = 4; break;
    case 0x00010114u: {
        u32 = 0; /* NdisMediaStateConnected */
        src = &u32; need = 4; break;
    }
    case 0x00010116u: u32 = 0x00010000u; src = &u32; need = 4; break;
    case 0x00010202u: /* OID_GEN_PHYSICAL_MEDIUM */
    case 0x00010213u: /* OID_GEN_PHYSICAL_MEDIUM_EX */
        u32 = 9; /* NdisPhysicalMediumNative802_11 */
        src = &u32; need = 4; break;
    case 0x00010207u: { /* OID_GEN_LINK_STATE */
        ls.Header.Type = NDIS_OBJECT_TYPE_DEFAULT;
        ls.Header.Revision = 1;
        ls.Header.Size = sizeof(ls);
        ls.MediaConnectState = 1;
        ls.MediaDuplexState = 2;
        ls.XmitLinkSpeed = 866000000ULL;
        ls.RcvLinkSpeed = 866000000ULL;
        src = &ls; need = sizeof(ls); break;
    }
    case 0x00020106u: { /* OID_GEN_STATISTICS */
        static struct {
            NDIS_OBJECT_HEADER Header;
            ULONG SupportedStatistics;
            ULONG64 ifInDiscards;
            ULONG64 ifInErrors;
            ULONG64 ifHCInOctets;
            ULONG64 ifHCInUcastPkts;
            ULONG64 ifHCInMulticastPkts;
            ULONG64 ifHCInBroadcastPkts;
            ULONG64 ifHCOutOctets;
            ULONG64 ifHCOutUcastPkts;
            ULONG64 ifHCOutMulticastPkts;
            ULONG64 ifHCOutBroadcastPkts;
            ULONG64 ifOutErrors;
            ULONG64 ifOutDiscards;
            ULONG64 ifHCInUcastOctets;
            ULONG64 ifHCInMulticastOctets;
            ULONG64 ifHCInBroadcastOctets;
            ULONG64 ifHCOutUcastOctets;
            ULONG64 ifHCOutMulticastOctets;
            ULONG64 ifHCOutBroadcastOctets;
        } stats = {};
        stats.Header.Type = NDIS_OBJECT_TYPE_DEFAULT;
        stats.Header.Revision = 1;
        stats.Header.Size = sizeof(stats);
        stats.SupportedStatistics = 0x00003FFFu;
        src = &stats; need = sizeof(stats); break;
    }
    case 0x01010101u:
    case 0x01010102u: {
        struct nw_wifi_status wst = {};
        nw_wifi_status_get(&wst);
        if (wst.mac[0] || wst.mac[1] || wst.mac[2]) k_memcpy(mac, wst.mac, 6);
        src = mac; need = 6; break;
    }
    case 0x01010104u: u32 = 32; src = &u32; need = 4; break;
    default: return NDIS_STATUS_INVALID_OID;
    }

    req->DATA.QUERY_INFORMATION.BytesNeeded = need;
    if (len < need) return NDIS_STATUS_BUFFER_TOO_SHORT;
    k_memcpy(buf, src, need);
    req->DATA.QUERY_INFORMATION.BytesWritten = need;
    return NDIS_STATUS_SUCCESS;
}

static void MpUnload(PDRIVER_OBJECT drv) {
    (void)drv;
    if (g_ndis_ctrl_dev) { NdisDeregisterDeviceEx(g_ndis_ctrl_dev); g_ndis_ctrl_dev = NULL; }
    if (g_ndis_driver) { NdisMDeregisterMiniportDriver(g_ndis_driver); g_ndis_driver = NULL; }
}

extern "C" int PianoWcnRegisterNdis(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath,
                                    PDRIVER_DISPATCH create_close, PDRIVER_DISPATCH ioctl) {
    NDIS_MINIPORT_DRIVER_CHARACTERISTICS ch = {};
    ch.Header.Type = NDIS_OBJECT_TYPE_MINIPORT_DRIVER_CHARACTERISTICS;
    ch.Header.Revision = 2;
    ch.Header.Size = sizeof(ch);
    ch.MajorNdisVersion = 6;
    ch.MinorNdisVersion = 20;
    ch.MajorDriverVersion = 1;
    ch.MinorDriverVersion = 0;
    ch.InitializeHandlerEx = (PVOID)MpInitializeEx;
    ch.HaltHandlerEx = (PVOID)MpHaltEx;
    ch.UnloadHandler = (PVOID)MpUnload;
    ch.PauseHandler = (PVOID)MpPause;
    ch.RestartHandler = (PVOID)MpRestart;
    ch.OidRequestHandler = (PVOID)MpOidRequest;
    ch.SendNetBufferListsHandler = (PVOID)MpSendNbl;
    ch.ReturnNetBufferListsHandler = (PVOID)MpReturnNbl;
    ch.CancelSendHandler = (PVOID)MpCancelSend;
    ch.ShutdownHandlerEx = (PVOID)MpShutdownEx;
    ch.CancelOidRequestHandler = (PVOID)MpCancelOid;

    NDIS_STATUS st = NdisMRegisterMiniportDriver(DriverObject, RegistryPath, NULL, &ch, &g_ndis_driver);
    if (st != NDIS_STATUS_SUCCESS) return (int)st;

    UNICODE_STRING dev_name, sym_name;
    RtlInitUnicodeString(&dev_name, (PCWSTR)u"\\Device\\PianoWcn7860");
    RtlInitUnicodeString(&sym_name, (PCWSTR)u"\\DosDevices\\PianoWcn7860");
    PDRIVER_DISPATCH mj[28] = {};
    mj[IRP_MJ_CREATE] = create_close;
    mj[IRP_MJ_CLOSE] = create_close;
    mj[14] = ioctl;

    NDIS_DEVICE_OBJECT_ATTRIBUTES doa = {};
    doa.Header.Type = NDIS_OBJECT_TYPE_DEVICE_OBJECT_ATTRIBUTES;
    doa.Header.Revision = 1;
    doa.Header.Size = sizeof(doa);
    doa.DeviceName = &dev_name;
    doa.SymbolicName = &sym_name;
    doa.MajorFunctions = mj;
    NdisRegisterDeviceEx(g_ndis_driver, &doa, &g_ndis_ctrl_obj, &g_ndis_ctrl_dev);
    return 0;
}
