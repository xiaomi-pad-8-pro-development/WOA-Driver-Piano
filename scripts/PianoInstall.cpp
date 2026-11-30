#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <setupapi.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdarg.h>

typedef BOOL (WINAPI *PFN_UpdateDriver)(HWND, LPCWSTR, LPCWSTR, DWORD, PBOOL);
#define INSTALLFLAG_FORCE 0x00000001

static FILE *g_logf = NULL;
static void logmsg(const wchar_t *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    vwprintf(fmt, ap);
    va_end(ap);
    if (g_logf) {
        va_start(ap, fmt);
        vfwprintf(g_logf, fmt, ap);
        va_end(ap);
        fflush(g_logf);
    }
}

static BOOL is_elevated(void) {
    BOOL elev = FALSE;
    HANDLE tok = NULL;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &tok)) {
        TOKEN_ELEVATION te = {};
        DWORD sz = sizeof(te);
        if (GetTokenInformation(tok, TokenElevation, &te, sizeof(te), &sz))
            elev = te.TokenIsElevated;
        CloseHandle(tok);
    }
    return elev;
}

static BOOL hwid_exists(const wchar_t *hwid, const GUID *cls_guid) {
    HDEVINFO devs = SetupDiGetClassDevsW(cls_guid, NULL, NULL, DIGCF_PRESENT);
    if (devs == INVALID_HANDLE_VALUE) return FALSE;
    SP_DEVINFO_DATA did = { sizeof(did) };
    BOOL found = FALSE;
    for (DWORD i = 0; SetupDiEnumDeviceInfo(devs, i, &did); i++) {
        wchar_t buf[256] = {};
        DWORD reg_type = 0, req = 0;
        if (SetupDiGetDeviceRegistryPropertyW(devs, &did, SPDRP_HARDWAREID, &reg_type, (BYTE *)buf, sizeof(buf) - 2, &req)) {
            for (const wchar_t *p = buf; *p; p += wcslen(p) + 1) {
                if (_wcsicmp(p, hwid) == 0) { found = TRUE; break; }
            }
        }
        if (found) break;
    }
    SetupDiDestroyDeviceInfoList(devs);
    return found;
}

static int install_root_inf(const wchar_t *hwid, const wchar_t *inf_path, const GUID *cls_guid, const wchar_t *cls_name) {
    if (GetFileAttributesW(inf_path) == INVALID_FILE_ATTRIBUTES) {
        logmsg(L"[%ls] INF not found: %ls (skipping)\n", hwid, inf_path);
        return 0;
    }
    if (!hwid_exists(hwid, cls_guid)) {
        HDEVINFO devs = SetupDiCreateDeviceInfoList(cls_guid, NULL);
        if (devs == INVALID_HANDLE_VALUE) {
            logmsg(L"[%ls] SetupDiCreateDeviceInfoList failed: %lu\n", hwid, GetLastError());
            return 1;
        }

        SP_DEVINFO_DATA did = { sizeof(did) };
        if (!SetupDiCreateDeviceInfoW(devs, cls_name, cls_guid, NULL, NULL, DICD_GENERATE_ID, &did)) {
            logmsg(L"[%ls] SetupDiCreateDeviceInfoW failed: %lu\n", hwid, GetLastError());
            SetupDiDestroyDeviceInfoList(devs);
            return 1;
        }

        wchar_t multisz[128] = {};
        wcscpy(multisz, hwid);
        DWORD bytes = (DWORD)((wcslen(hwid) + 2) * sizeof(wchar_t));
        if (!SetupDiSetDeviceRegistryPropertyW(devs, &did, SPDRP_HARDWAREID, (const BYTE *)multisz, bytes)) {
            logmsg(L"[%ls] SetupDiSetDeviceRegistryPropertyW failed: %lu\n", hwid, GetLastError());
            SetupDiDestroyDeviceInfoList(devs);
            return 1;
        }

        if (!SetupDiCallClassInstaller(DIF_REGISTERDEVICE, devs, &did)) {
            logmsg(L"[%ls] DIF_REGISTERDEVICE failed: %lu\n", hwid, GetLastError());
            SetupDiDestroyDeviceInfoList(devs);
            return 1;
        }
        SetupDiDestroyDeviceInfoList(devs);
    } else {
        logmsg(L"[%ls] Device already exists, updating driver...\n", hwid);
    }

    BOOL reboot = FALSE;
    HMODULE hNewDev = LoadLibraryW(L"newdev.dll");
    PFN_UpdateDriver pUpdate = hNewDev ? (PFN_UpdateDriver)GetProcAddress(hNewDev, "UpdateDriverForPlugAndPlayDevicesW") : NULL;
    if (!pUpdate || !pUpdate(NULL, hwid, inf_path, INSTALLFLAG_FORCE, &reboot)) {
        logmsg(L"[%ls] UpdateDriverForPlugAndPlayDevicesW failed: %lu\n", hwid, GetLastError());
        return 1;
    }

    logmsg(L"[%ls] Installed OK (reboot=%d)\n", hwid, (int)reboot);
    return 0;
}

int main(void) {
    if (!is_elevated()) {
        wchar_t exe[MAX_PATH] = {};
        GetModuleFileNameW(NULL, exe, MAX_PATH);
        ShellExecuteW(NULL, L"runas", exe, L"--elevated", NULL, SW_SHOWNORMAL);
        return 0;
    }
    g_logf = _wfopen(L"C:\\PianoTest\\install_log.txt", L"w");
    static const GUID GUID_DEVCLASS_NET = { 0x4d36e972, 0xe325, 0x11ce, { 0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18 } };
    static const GUID GUID_DEVCLASS_DISPLAY = { 0x4d36e968, 0xe325, 0x11ce, { 0xbf, 0xc1, 0x08, 0x00, 0x2b, 0xe1, 0x03, 0x18 } };
    int rc = install_root_inf(L"Root\\PianoWcn7860", L"C:\\PianoTest\\PianoWcn7860.inf", &GUID_DEVCLASS_NET, L"Net");
    rc |= install_root_inf(L"Root\\PianoA830", L"C:\\PianoTest\\PianoA830.inf", &GUID_DEVCLASS_DISPLAY, L"Display");
    logmsg(L"Done rc=%d. Press Enter to close...\n", rc);
    if (g_logf) fclose(g_logf);
    getchar();
    return rc;
}
