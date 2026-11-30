#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "PianoWcnIoctl.h"

static const char *state_name(uint32_t s) {
    switch (s) {
    case 0: return "OFF";
    case 1: return "IDLE";
    case 2: return "SCANNING";
    case 3: return "AUTH";
    case 4: return "ASSOC";
    case 5: return "KEYS";
    case 6: return "UP";
    default: return "UNKNOWN";
    }
}

static bool wcn_ioctl(HANDLE h, uint32_t method, const void *in, DWORD in_sz, void *out, DWORD out_sz) {
    DWORD bytes = 0;
    return DeviceIoControl(h, PIANO_WCN_IOCTL(method), (LPVOID)in, in_sz, out, out_sz, &bytes, NULL) != 0;
}

static void print_bss_list(HANDLE h) {
    PianoWcnBssCount cnt = {};
    if (!wcn_ioctl(h, PIANO_WCN_METHOD_BSS_COUNT, NULL, 0, &cnt, sizeof(cnt))) {
        printf("BSS_COUNT failed (%lu)\n", GetLastError());
        return;
    }
    printf("Visible BSS count: %d\n", cnt.count);
    for (int i = 0; i < cnt.count; i++) {
        PianoWcnBssReq req = { i };
        PianoWcnBssInfo info = {};
        if (wcn_ioctl(h, PIANO_WCN_METHOD_BSS_GET, &req, sizeof(req), &info, sizeof(info))) {
            char ssid[33] = {};
            int len = info.ssid_len > 32 ? 32 : info.ssid_len;
            memcpy(ssid, info.ssid, len);
            printf("  [%2d] %02x:%02x:%02x:%02x:%02x:%02x  %4u MHz  %4d dBm  %s\n",
                   i, info.bssid[0], info.bssid[1], info.bssid[2], info.bssid[3], info.bssid[4], info.bssid[5],
                   info.freq_mhz, info.signal_dbm, len ? ssid : "<hidden>");
        }
    }
}

int main(int argc, char **argv) {
    HANDLE h = CreateFileW(L"\\\\.\\PianoWcn7860", GENERIC_READ | GENERIC_WRITE,
                           FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        printf("Failed to open \\\\.\\PianoWcn7860 (err=%lu)\n", GetLastError());
        return 1;
    }

    const char *cmd = argc > 1 ? argv[1] : "status";
    if (strcmp(cmd, "status") == 0) {
        PianoWcnStatus st = {};
        if (!wcn_ioctl(h, PIANO_WCN_METHOD_STATUS, NULL, 0, &st, sizeof(st))) {
            printf("STATUS failed (%lu)\n", GetLastError());
            CloseHandle(h);
            return 1;
        }
        char ssid[33] = {};
        int slen = st.ssid_len > 32 ? 32 : st.ssid_len;
        memcpy(ssid, st.ssid, slen);
        printf("State: %s (%u)  Result: %d  Stage: %u  Scans: %u  BSS: %u  Err: %d\n",
               state_name(st.state), st.state, st.result, st.stage, st.scans, st.bss_seen, st.last_err);
        printf("MAC: %02x:%02x:%02x:%02x:%02x:%02x  Channels: %u  Frames: %u  Beacons: %u\n",
               st.mac[0], st.mac[1], st.mac[2], st.mac[3], st.mac[4], st.mac[5],
               st.channels, st.frames, st.beacons);
        if (slen > 0) {
            printf("Connected SSID: %s  BSSID: %02x:%02x:%02x:%02x:%02x:%02x  %u MHz  %d dBm\n",
                   ssid, st.bssid[0], st.bssid[1], st.bssid[2], st.bssid[3], st.bssid[4], st.bssid[5],
                   st.freq_mhz, st.signal_dbm);
        }
    } else if (strcmp(cmd, "scan") == 0) {
        PianoWcnScanReq req = {};
        if (argc > 2) {
            size_t l = strlen(argv[2]);
            if (l > 32) l = 32;
            req.ssid_len = (uint32_t)l;
            memcpy(req.ssid, argv[2], l);
        }
        if (!wcn_ioctl(h, PIANO_WCN_METHOD_SCAN, &req, sizeof(req), NULL, 0)) {
            printf("SCAN failed (%lu)\n", GetLastError());
            CloseHandle(h);
            return 1;
        }
        printf("Scan queued, waiting 4s...\n");
        Sleep(4000);
        print_bss_list(h);
    } else if (strcmp(cmd, "list") == 0) {
        print_bss_list(h);
    } else if (strcmp(cmd, "connect") == 0 && argc >= 3) {
        PianoWcnConnectReq req = {};
        size_t sl = strlen(argv[2]);
        if (sl > 32) sl = 32;
        req.ssid_len = (uint32_t)sl;
        memcpy(req.ssid, argv[2], sl);
        if (argc >= 4) {
            size_t pl = strlen(argv[3]);
            if (pl > 63) pl = 63;
            req.pass_len = (uint32_t)pl;
            memcpy(req.pass, argv[3], pl);
        }
        if (!wcn_ioctl(h, PIANO_WCN_METHOD_CONNECT, &req, sizeof(req), NULL, 0)) {
            printf("CONNECT failed (%lu)\n", GetLastError());
            CloseHandle(h);
            return 1;
        }
        printf("Connect requested for '%s'\n", argv[2]);
    } else if (strcmp(cmd, "disconnect") == 0) {
        wcn_ioctl(h, PIANO_WCN_METHOD_DISCONNECT, NULL, 0, NULL, 0);
        printf("Disconnected\n");
    } else {
        printf("Usage: PianoWifi.exe [status | scan [ssid] | list | connect <ssid> [pass] | disconnect]\n");
    }

    CloseHandle(h);
    return 0;
}
