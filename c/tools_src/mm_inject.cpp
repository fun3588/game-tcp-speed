#include <windows.h>
#include <stdio.h>
#include <string>
#include "manual_map.h"

static bool EnableDebugPrivilege() {
    HANDLE tok = NULL;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES | TOKEN_QUERY, &tok))
        return false;
    LUID luid = {};
    if (!LookupPrivilegeValueW(NULL, L"SeDebugPrivilege", &luid)) { CloseHandle(tok); return false; }
    TOKEN_PRIVILEGES tp = {};
    tp.PrivilegeCount = 1;
    tp.Privileges[0].Luid = luid;
    tp.Privileges[0].Attributes = SE_PRIVILEGE_ENABLED;
    bool ok = !!AdjustTokenPrivileges(tok, FALSE, &tp, sizeof(tp), NULL, NULL)
              && GetLastError() == ERROR_SUCCESS;
    CloseHandle(tok);
    return ok;
}

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) {
        printf("usage: mm_inject.exe <pid> <dllpath> [map|loadlib]\n");
        return 2;
    }
    DWORD pid = (DWORD)_wtoi(argv[1]);
    const wchar_t* dll = argv[2];
    bool useLoadLib = (argc >= 4 && _wcsicmp(argv[3], L"loadlib") == 0);

    printf("[*] %s privilege: %s\n", "SeDebug", EnableDebugPrivilege() ? "on" : "off");
    printf("[*] target pid=%lu dll=%ls mode=%s\n", pid, dll, useLoadLib ? "LoadLibrary" : "manual-map");

    HANDLE hp = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
                            PROCESS_VM_OPERATION | PROCESS_VM_WRITE | PROCESS_VM_READ,
                            FALSE, pid);
    if (!hp) {
        printf("[X] OpenProcess failed err=%lu\n", GetLastError());
        return 1;
    }

    if (useLoadLib) {
        char ansi[MAX_PATH] = {0};
        WideCharToMultiByte(CP_ACP, 0, dll, -1, ansi, MAX_PATH, NULL, NULL);
        size_t len = strlen(ansi) + 1;
        void* mem = VirtualAllocEx(hp, NULL, len, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
        if (!mem) { printf("[X] VirtualAllocEx %lu\n", GetLastError()); CloseHandle(hp); return 1; }
        WriteProcessMemory(hp, mem, ansi, len, NULL);
        HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
        LPTHREAD_START_ROUTINE fn = (LPTHREAD_START_ROUTINE)GetProcAddress(k32, "LoadLibraryA");
        HANDLE th = CreateRemoteThread(hp, NULL, 0, fn, mem, 0, NULL);
        DWORD wr = WaitForSingleObject(th, 10000);
        DWORD mod = 0;
        GetExitCodeThread(th, &mod);
        CloseHandle(th);
        VirtualFreeEx(hp, mem, 0, MEM_RELEASE);
        printf("[*] LoadLibrary result: wait=%lu hmodule=0x%lX %s\n", wr, mod,
               mod ? "LOADED" : "REJECTED/NULL");
        CloseHandle(hp);
        return mod ? 0 : 1;
    }

    ManualMapResult r = {};
    BOOL ok = ManualMapDll(hp, dll, [&] {
        static char b[MAX_PATH] = {0};
        WideCharToMultiByte(CP_ACP, 0, dll, -1, b, MAX_PATH, NULL, NULL);
        return b;
    }(), &r);

    printf("[%s] %s\n", ok ? "+" : "X", r.detail);
    if (ok)
        printf("    imageBase=0x%llX  GTS_Init=+0x%X  GTS_Shutdown=+0x%X  initExit=0x%lX\n",
               (unsigned long long)r.imageBase, r.initRva, r.shutdownRva, r.initExitCode);

    CloseHandle(hp);
    return ok ? 0 : 1;
}
