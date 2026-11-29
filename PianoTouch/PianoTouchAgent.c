#include <stdint.h>
#include <stddef.h>
#include "PianoTouchShared.h"

typedef uint32_t DWORD, UINT32, BOOL;
typedef int32_t  LONG, INT32;
typedef uint64_t UINT64, ULONG_PTR;
typedef void    *HANDLE, *HWND, *HINSTANCE;
typedef const uint16_t *LPCWSTR;

#define INVALID_HANDLE_VALUE ((HANDLE)(intptr_t)-1)
#define GENERIC_READ         0x80000000u
#define GENERIC_WRITE        0x40000000u
#define FILE_SHARE_READ      1u
#define FILE_SHARE_WRITE     2u
#define CREATE_ALWAYS        2u
#define OPEN_EXISTING        3u

#define PT_TOUCH             2u
#define TOUCH_FEEDBACK_DEFAULT 1u

#define POINTER_FLAG_NONE       0x00000000u
#define POINTER_FLAG_INRANGE    0x00000002u
#define POINTER_FLAG_INCONTACT  0x00000004u
#define POINTER_FLAG_DOWN       0x00010000u
#define POINTER_FLAG_UPDATE     0x00020000u
#define POINTER_FLAG_UP         0x00040000u

#define TOUCH_MASK_CONTACTAREA  0x00000001u
#define TOUCH_MASK_ORIENTATION  0x00000002u
#define TOUCH_MASK_PRESSURE     0x00000004u

typedef struct { LONG x, y; } POINT;
typedef struct { LONG left, top, right, bottom; } RECT;

typedef struct {
    UINT32 pointerType;
    UINT32 pointerId;
    UINT32 frameId;
    UINT32 pointerFlags;
    HANDLE sourceDevice;
    HWND   hwndTarget;
    POINT  ptPixelLocation;
    POINT  ptHimetricLocation;
    POINT  ptPixelLocationRaw;
    POINT  ptHimetricLocationRaw;
    DWORD  dwTime;
    UINT32 historyCount;
    INT32  InputData;
    DWORD  dwKeyStates;
    UINT64 PerformanceCount;
    INT32  ButtonChangeType;
} POINTER_INFO;

typedef struct {
    POINTER_INFO pointerInfo;
    UINT32 touchFlags;
    UINT32 touchMask;
    RECT   rcContact;
    RECT   rcContactRaw;
    UINT32 orientation;
    UINT32 pressure;
} POINTER_TOUCH_INFO;

__declspec(dllimport) HANDLE CreateFileW(LPCWSTR lpFileName, DWORD dwDesiredAccess, DWORD dwShareMode, void *lpSecurityAttributes, DWORD dwCreationDisposition, DWORD dwFlagsAndAttributes, HANDLE hTemplateFile);
__declspec(dllimport) BOOL ReadFile(HANDLE hFile, void *lpBuffer, DWORD nNumberOfBytesToRead, DWORD *lpNumberOfBytesRead, void *lpOverlapped);
__declspec(dllimport) BOOL WriteFile(HANDLE hFile, const void *lpBuffer, DWORD nNumberOfBytesToWrite, DWORD *lpNumberOfBytesWritten, void *lpOverlapped);
__declspec(dllimport) BOOL CloseHandle(HANDLE hObject);
__declspec(dllimport) void Sleep(DWORD dwMilliseconds);
__declspec(dllimport) DWORD GetLastError(void);
__declspec(dllimport) BOOL InitializeTouchInjection(UINT32 maxCount, DWORD dwMode);
__declspec(dllimport) BOOL InjectTouchInput(UINT32 count, const POINTER_TOUCH_INFO *contacts);

static void zero_mem(void *p, size_t n) {
    uint8_t *b = (uint8_t *)p;
    for (size_t i = 0; i < n; ++i) b[i] = 0;
}

static size_t str_len(const char *s) {
    size_t n = 0;
    while (s[n]) ++n;
    return n;
}

static void log_write(HANDLE hLog, const char *s) {
    if (hLog == INVALID_HANDLE_VALUE) return;
    DWORD w = 0;
    WriteFile(hLog, s, (DWORD)str_len(s), &w, NULL);
}

static void log_hex(HANDLE hLog, const char *prefix, uint32_t v) {
    static const char hex[] = "0123456789abcdef";
    char buf[14];
    log_write(hLog, prefix);
    buf[0] = '0'; buf[1] = 'x';
    for (int i = 0; i < 8; ++i) buf[2 + i] = hex[(v >> (28 - 4 * i)) & 0xf];
    buf[10] = '\r'; buf[11] = '\n'; buf[12] = '\0';
    log_write(hLog, buf);
}

int WinMainCRTStartup(void) {
    HANDLE hLog = CreateFileW(L"C:\\Users\\Public\\PianoTouchAgent.log", GENERIC_WRITE, FILE_SHARE_READ, NULL, CREATE_ALWAYS, 0x80, NULL);

    HANDLE hDev = INVALID_HANDLE_VALUE;
    for (int tries = 0; tries < 30; ++tries) {
        hDev = CreateFileW(L"\\\\.\\PianoTouch", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        if (hDev != INVALID_HANDLE_VALUE) break;
        Sleep(500);
    }
    log_hex(hLog, "OpenDev=", hDev != INVALID_HANDLE_VALUE ? 1u : GetLastError());
    if (hDev == INVALID_HANDLE_VALUE) {
        if (hLog != INVALID_HANDLE_VALUE) CloseHandle(hLog);
        return 1;
    }

    PIANO_TOUCH_STATE st;
    int dumped_klog = 0;
    int inj_inited = 0;
    int logged_touch = 0;
    uint32_t last_seq = 0;
    uint8_t prev_active[PIANO_MAX_CONTACTS];
    uint8_t miss_cnt[PIANO_MAX_CONTACTS];
    uint16_t prev_x[PIANO_MAX_CONTACTS];
    uint16_t prev_y[PIANO_MAX_CONTACTS];
    zero_mem(prev_active, sizeof(prev_active));
    zero_mem(miss_cnt, sizeof(miss_cnt));
    zero_mem(prev_x, sizeof(prev_x));
    zero_mem(prev_y, sizeof(prev_y));

    for (;;) {
        DWORD got = 0;
        if (ReadFile(hDev, &st, sizeof(st), &got, NULL) && got == sizeof(st) && st.magic == PIANO_TOUCH_MAGIC) {
            if (!dumped_klog && st.init_rc != 1) {
                dumped_klog = 1;
                log_hex(hLog, "init_rc=", (uint32_t)st.init_rc);
                log_write(hLog, st.log);
            }
            if (!inj_inited && st.init_rc == 0) {
                inj_inited = 1;
                BOOL initOk = InitializeTouchInjection(PIANO_MAX_CONTACTS, TOUCH_FEEDBACK_DEFAULT);
                log_hex(hLog, "InitTouchInj=", (uint32_t)initOk);
            }
            if (inj_inited && st.seq != last_seq) {
                last_seq = st.seq;

                uint8_t cur_active[PIANO_MAX_CONTACTS];
                uint16_t cur_x[PIANO_MAX_CONTACTS];
                uint16_t cur_y[PIANO_MAX_CONTACTS];
                zero_mem(cur_active, sizeof(cur_active));
                for (uint32_t i = 0; i < st.count && i < PIANO_MAX_CONTACTS; ++i) {
                    if (st.contacts[i].active) {
                        uint8_t slot = st.contacts[i].slot % PIANO_MAX_CONTACTS;
                        cur_active[slot] = 1;
                        cur_x[slot] = st.contacts[i].x;
                        cur_y[slot] = st.contacts[i].y;
                    }
                }

                POINTER_TOUCH_INFO infos[PIANO_MAX_CONTACTS];
                UINT32 cnt = 0;
                for (uint32_t s = 0; s < PIANO_MAX_CONTACTS; ++s) {
                    if (!cur_active[s] && !prev_active[s]) continue;
                    POINTER_TOUCH_INFO *ti = &infos[cnt++];
                    zero_mem(ti, sizeof(*ti));
                    ti->pointerInfo.pointerType = PT_TOUCH;
                    ti->pointerInfo.pointerId = s;
                    ti->touchMask = TOUCH_MASK_CONTACTAREA | TOUCH_MASK_ORIENTATION | TOUCH_MASK_PRESSURE;
                    ti->orientation = 90;
                    ti->pressure = 1024;

                    uint16_t x = cur_active[s] ? cur_x[s] : prev_x[s];
                    uint16_t y = cur_active[s] ? cur_y[s] : prev_y[s];
                    if (cur_active[s] && prev_active[s]) {
                        int dx = (int)x - (int)prev_x[s];
                        int dy = (int)y - (int)prev_y[s];
                        if (dx >= -12 && dx <= 12 && dy >= -12 && dy <= 12) {
                            x = prev_x[s];
                            y = prev_y[s];
                        }
                    }
                    ti->pointerInfo.ptPixelLocation.x = x;
                    ti->pointerInfo.ptPixelLocation.y = y;
                    ti->rcContact.left   = (x >= 4) ? (LONG)x - 4 : 0;
                    ti->rcContact.right  = (LONG)x + 4;
                    ti->rcContact.top    = (y >= 4) ? (LONG)y - 4 : 0;
                    ti->rcContact.bottom = (LONG)y + 4;

                    if (cur_active[s] && !prev_active[s]) {
                        ti->pointerInfo.pointerFlags = POINTER_FLAG_DOWN | POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT;
                    } else if (cur_active[s] && prev_active[s]) {
                        ti->pointerInfo.pointerFlags = POINTER_FLAG_UPDATE | POINTER_FLAG_INRANGE | POINTER_FLAG_INCONTACT;
                    } else {
                        ti->touchMask = 0;
                        ti->pointerInfo.pointerFlags = POINTER_FLAG_UP;
                    }

                    prev_active[s] = cur_active[s];
                    prev_x[s] = x;
                    prev_y[s] = y;
                }

                if (cnt > 0) {
                    BOOL ok = InjectTouchInput(cnt, infos);
                    if (logged_touch < 5) {
                        logged_touch++;
                        log_hex(hLog, "inj_ok=", (uint32_t)ok);
                        if (!ok) log_hex(hLog, "inj_err=", GetLastError());
                    }
                }
            }
        }
        Sleep(4);
    }
    CloseHandle(hDev);
    return 0;
}
