#include <stdint.h>
#include <stddef.h>

typedef uint32_t DWORD, BOOL;
typedef uint16_t WORD, WCHAR;
typedef uint8_t  BYTE;
typedef void    *HANDLE, *LPVOID, *SERVICE_STATUS_HANDLE;
typedef const WCHAR *LPCWSTR;
typedef WCHAR *LPWSTR;

#define SERVICE_WIN32_OWN_PROCESS 0x00000010u
#define SERVICE_START_PENDING     0x00000002u
#define SERVICE_RUNNING           0x00000004u
#define SERVICE_STOPPED           0x00000001u
#define SERVICE_ACCEPT_STOP       0x00000001u
#define SERVICE_CONTROL_STOP      0x00000001u

#define TOKEN_ALL_ACCESS          0x000F01FFu
#define SecurityImpersonation     2
#define TokenPrimary              1
#define TokenSessionId            12
#define TokenLinkedToken          19
#define CREATE_NO_WINDOW          0x08000000u

typedef struct {
    DWORD dwServiceType;
    DWORD dwCurrentState;
    DWORD dwControlsAccepted;
    DWORD dwWin32ExitCode;
    DWORD dwServiceSpecificExitCode;
    DWORD dwCheckPoint;
    DWORD dwWaitHint;
} SERVICE_STATUS;

typedef void (*LPSERVICE_MAIN_FUNCTIONW)(DWORD dwArgc, LPWSTR *lpszArgv);
typedef void (*LPHANDLER_FUNCTION)(DWORD dwControl);

typedef struct {
    LPWSTR lpServiceName;
    LPSERVICE_MAIN_FUNCTIONW lpServiceProc;
} SERVICE_TABLE_ENTRYW;

typedef struct {
    DWORD  cb;
    LPWSTR lpReserved;
    LPWSTR lpDesktop;
    LPWSTR lpTitle;
    DWORD  dwX, dwY, dwXSize, dwYSize;
    DWORD  dwXCountChars, dwYCountChars;
    DWORD  dwFillAttribute;
    DWORD  dwFlags;
    WORD   wShowWindow;
    WORD   cbReserved2;
    BYTE  *lpReserved2;
    HANDLE hStdInput, hStdOutput, hStdError;
} STARTUPINFOW;

typedef struct {
    HANDLE hProcess;
    HANDLE hThread;
    DWORD  dwProcessId;
    DWORD  dwThreadId;
} PROCESS_INFORMATION;

__declspec(dllimport) BOOL StartServiceCtrlDispatcherW(const SERVICE_TABLE_ENTRYW *lpServiceStartTable);
__declspec(dllimport) SERVICE_STATUS_HANDLE RegisterServiceCtrlHandlerW(LPCWSTR lpServiceName, LPHANDLER_FUNCTION lpHandlerProc);
__declspec(dllimport) BOOL SetServiceStatus(SERVICE_STATUS_HANDLE hServiceStatus, SERVICE_STATUS *lpServiceStatus);
__declspec(dllimport) HANDLE GetCurrentProcess(void);
__declspec(dllimport) BOOL OpenProcessToken(HANDLE ProcessHandle, DWORD DesiredAccess, HANDLE *TokenHandle);
__declspec(dllimport) BOOL DuplicateTokenEx(HANDLE hExistingToken, DWORD dwDesiredAccess, void *lpTokenAttributes, int ImpersonationLevel, int TokenType, HANDLE *phNewToken);
__declspec(dllimport) BOOL SetTokenInformation(HANDLE TokenHandle, int TokenInformationClass, void *TokenInformation, DWORD TokenInformationLength);
__declspec(dllimport) BOOL GetTokenInformation(HANDLE TokenHandle, int TokenInformationClass, void *TokenInformation, DWORD TokenInformationLength, DWORD *ReturnLength);
__declspec(dllimport) BOOL WTSQueryUserToken(DWORD SessionId, HANDLE *phToken);
__declspec(dllimport) BOOL CreateProcessAsUserW(HANDLE hToken, LPCWSTR lpApplicationName, LPWSTR lpCommandLine, void *lpProcessAttributes, void *lpThreadAttributes, BOOL bInheritHandles, DWORD dwCreationFlags, void *lpEnvironment, LPCWSTR lpCurrentDirectory, STARTUPINFOW *lpStartupInfo, PROCESS_INFORMATION *lpProcessInformation);
__declspec(dllimport) DWORD WTSGetActiveConsoleSessionId(void);
__declspec(dllimport) DWORD WaitForSingleObject(HANDLE hHandle, DWORD dwMilliseconds);
__declspec(dllimport) BOOL CloseHandle(HANDLE hObject);
__declspec(dllimport) void Sleep(DWORD dwMilliseconds);

static SERVICE_STATUS_HANDLE g_ssh = NULL;
static SERVICE_STATUS g_ss;
static volatile int g_stop = 0;

static void zero_mem(void *p, size_t n) {
    uint8_t *b = (uint8_t *)p;
    for (size_t i = 0; i < n; ++i) b[i] = 0;
}

static void SvcCtrlHandler(DWORD ctrl) {
    if (ctrl == SERVICE_CONTROL_STOP) {
        g_stop = 1;
        g_ss.dwCurrentState = SERVICE_STOPPED;
        SetServiceStatus(g_ssh, &g_ss);
    }
}

static void launch_agent_in_session(DWORD sessionId) {
    HANDLE hUserTok = NULL, hElevTok = NULL, hDup = NULL;
    if (!WTSQueryUserToken(sessionId, &hUserTok) || !hUserTok) return;
    DWORD retLen = 0;
    if (!GetTokenInformation(hUserTok, TokenLinkedToken, &hElevTok, sizeof(hElevTok), &retLen) || !hElevTok) {
        hElevTok = hUserTok;
    }
    if (DuplicateTokenEx(hElevTok, TOKEN_ALL_ACCESS, NULL, SecurityImpersonation, TokenPrimary, &hDup)) {
        STARTUPINFOW si;
        PROCESS_INFORMATION pi;
        zero_mem(&si, sizeof(si));
        zero_mem(&pi, sizeof(pi));
        si.cb = sizeof(si);
        si.lpDesktop = (LPWSTR)L"winsta0\\default";
        if (CreateProcessAsUserW(hDup, L"C:\\Windows\\System32\\PianoTouchAgent.exe", NULL,
                                 NULL, NULL, 0, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            while (!g_stop) {
                if (WaitForSingleObject(pi.hProcess, 1000) == 0) break;
                if (WTSGetActiveConsoleSessionId() != sessionId) break;
            }
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        CloseHandle(hDup);
    }
    if (hElevTok != hUserTok) CloseHandle(hElevTok);
    CloseHandle(hUserTok);
}

static void SvcMain(DWORD argc, LPWSTR *argv) {
    (void)argc; (void)argv;
    zero_mem(&g_ss, sizeof(g_ss));
    g_ss.dwServiceType = SERVICE_WIN32_OWN_PROCESS;
    g_ss.dwCurrentState = SERVICE_RUNNING;
    g_ss.dwControlsAccepted = SERVICE_ACCEPT_STOP;

    g_ssh = RegisterServiceCtrlHandlerW(L"PianoTouchSvc", SvcCtrlHandler);
    if (!g_ssh) return;
    SetServiceStatus(g_ssh, &g_ss);

    Sleep(3000);
    while (!g_stop) {
        DWORD sid = WTSGetActiveConsoleSessionId();
        if (sid != 0xFFFFFFFFu) {
            launch_agent_in_session(sid);
        }
        Sleep(1000);
    }
}

int mainCRTStartup(void) {
    SERVICE_TABLE_ENTRYW table[2];
    table[0].lpServiceName = (LPWSTR)L"PianoTouchSvc";
    table[0].lpServiceProc = SvcMain;
    table[1].lpServiceName = NULL;
    table[1].lpServiceProc = NULL;
    StartServiceCtrlDispatcherW(table);
    return 0;
}
