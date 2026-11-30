#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <wincrypt.h>
#include <mscat.h>
#include <mssip.h>
#include <stdio.h>

int main(int argc, char **argv) {
    if (argc < 4) {
        printf("Usage: make_cat.exe <out.cat> <inf> <sys> [hwid]\n");
        return 1;
    }
    wchar_t wcat[MAX_PATH], winf[MAX_PATH], wsys[MAX_PATH], whwid[128];
    MultiByteToWideChar(CP_UTF8, 0, argv[1], -1, wcat, MAX_PATH);
    MultiByteToWideChar(CP_UTF8, 0, argv[2], -1, winf, MAX_PATH);
    MultiByteToWideChar(CP_UTF8, 0, argv[3], -1, wsys, MAX_PATH);
    if (argc >= 5) MultiByteToWideChar(CP_UTF8, 0, argv[4], -1, whwid, 128);
    else wcscpy(whwid, L"Root\\PianoWcn7860");

    const wchar_t *inf_base = wcsrchr(winf, L'\\'); inf_base = inf_base ? inf_base + 1 : winf;
    const wchar_t *sys_base = wcsrchr(wsys, L'\\'); sys_base = sys_base ? sys_base + 1 : wsys;

    HCRYPTPROV hProv = 0;
    CryptAcquireContextW(&hProv, NULL, NULL, PROV_RSA_FULL, CRYPT_VERIFYCONTEXT);

    HANDLE hCat = CryptCATOpen(wcat, CRYPTCAT_OPEN_CREATENEW, hProv, 0x100, 0);
    if (hCat == INVALID_HANDLE_VALUE) {
        printf("CryptCATOpen failed: %lu\n", GetLastError());
        return 1;
    }

    wchar_t os_val[] = L"10_ARM64,10_X64";
    CryptCATPutCatAttrInfo(hCat, L"OS", CRYPTCAT_ATTR_NAMEASCII | CRYPTCAT_ATTR_DATAASCII | CRYPTCAT_ATTR_AUTHENTICATED,
                           sizeof(os_val), (BYTE *)os_val);
    CryptCATPutCatAttrInfo(hCat, L"HWID1", CRYPTCAT_ATTR_NAMEASCII | CRYPTCAT_ATTR_DATAASCII | CRYPTCAT_ATTR_AUTHENTICATED,
                           (DWORD)((wcslen(whwid) + 1) * sizeof(wchar_t)), (BYTE *)whwid);

    const wchar_t *files[2] = { winf, wsys };
    const wchar_t *tags[2]  = { inf_base, sys_base };

    for (int i = 0; i < 2; i++) {
        GUID subj = {};
        if (!CryptSIPRetrieveSubjectGuid(files[i], NULL, &subj)) {
            GUID flat = { 0xDE351A42, 0x8E59, 0x11D0, { 0x8C, 0x47, 0x00, 0xC0, 0x4F, 0xC2, 0x95, 0xEE } };
            subj = flat;
        }
        SIP_DISPATCH_INFO sdi = { sizeof(sdi) };
        SIP_SUBJECTINFO ssi = { sizeof(ssi) };
        DWORD cbInd = 0;
        BYTE *pbInd = NULL;
        if (CryptSIPLoad(&subj, 0, &sdi)) {
            ssi.pgSubjectType = &subj;
            ssi.pwsFileName = files[i];
            ssi.DigestAlgorithm.pszObjId = (LPSTR)szOID_NIST_sha256;
            sdi.pfCreate(&ssi, &cbInd, NULL);
            if (cbInd) {
                pbInd = (BYTE *)LocalAlloc(LPTR, cbInd);
                sdi.pfCreate(&ssi, &cbInd, (SIP_INDIRECT_DATA *)pbInd);
            }
        }
        CRYPTCATMEMBER *m = CryptCATPutMemberInfo(hCat, (LPWSTR)files[i], (LPWSTR)tags[i], &subj, 0x100, cbInd, pbInd);
        if (pbInd) LocalFree(pbInd);
        if (!m) {
            printf("CryptCATPutMemberInfo(%d) failed: %lu\n", i, GetLastError());
            CryptCATClose(hCat);
            return 1;
        }
        CryptCATPutAttrInfo(hCat, m, L"File", CRYPTCAT_ATTR_NAMEASCII | CRYPTCAT_ATTR_DATAASCII | CRYPTCAT_ATTR_AUTHENTICATED,
                            (DWORD)((wcslen(tags[i]) + 1) * sizeof(wchar_t)), (BYTE *)tags[i]);
    }

    if (!CryptCATPersistStore(hCat)) {
        printf("CryptCATPersistStore failed: %lu\n", GetLastError());
        CryptCATClose(hCat);
        return 1;
    }
    CryptCATClose(hCat);
    printf("Created %s\n", argv[1]);
    return 0;
}
