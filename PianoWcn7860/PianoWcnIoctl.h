#pragma once
#include <stdint.h>

#define PIANO_WCN_IOCTL(m) (((0x22u) << 16) | ((0x810u + (m)) << 2))

enum {
    PIANO_WCN_METHOD_STATUS = 1,
    PIANO_WCN_METHOD_SCAN = 2,
    PIANO_WCN_METHOD_BSS_COUNT = 3,
    PIANO_WCN_METHOD_BSS_GET = 4,
    PIANO_WCN_METHOD_CONNECT = 5,
    PIANO_WCN_METHOD_DISCONNECT = 6,
    PIANO_WCN_METHOD_TX_REASONS = 7,
};

struct PianoWcnStatus {
    uint32_t state;
    int32_t result;
    uint8_t bssid[6];
    uint8_t ssid_len;
    uint8_t ssid[32];
    uint8_t pad0;
    uint32_t freq_mhz;
    int32_t signal_dbm;
    uint8_t mac[6];
    uint8_t pad1[2];
    uint32_t channels;
    uint32_t stage;
    uint32_t scans;
    uint32_t frames;
    uint32_t beacons;
    uint32_t bss_seen;
    int32_t last_err;
};

struct PianoWcnScanReq {
    uint32_t ssid_len;
    uint8_t ssid[32];
};

struct PianoWcnBssCount {
    int32_t count;
};

struct PianoWcnBssReq {
    int32_t index;
};

struct PianoWcnBssInfo {
    uint8_t bssid[6];
    uint8_t ssid_len;
    uint8_t ssid[32];
    uint8_t pad0;
    uint32_t freq_mhz;
    int32_t signal_dbm;
    uint16_t caps;
    uint16_t beacon_int;
    uint32_t age_ms;
};

struct PianoWcnConnectReq {
    uint32_t ssid_len;
    uint8_t ssid[32];
    uint8_t has_bssid;
    uint8_t bssid[6];
    uint8_t pad0;
    uint32_t pass_len;
    char pass[64];
};

struct PianoWcnTextReply {
    char text[256];
};
