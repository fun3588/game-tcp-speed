#include <windows.h>
#include <stdio.h>
#include <tlhelp32.h>
#include <string>
#include <vector>

// 测试工具：列举目标进程模块清单，判断 hook_proxy.dll 是否出现在 PEB 模块表里
// 用途：区分「手动映射（不在表里）→ 被内存扫描发现」与「LoadLibrary（在表里）→ 被模块枚举发现」
int wmain(int argc, wchar_t** argv) {
    DWORD pid = 0;
    if (argc >= 2) pid = (DWORD)_wtoi(argv[1]);
    if (!pid) { printf("usage: listmods.exe <pid>\n"); return 2; }

    HANDLE hSnap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (hSnap == INVALID_HANDLE_VALUE) {
        printf("[X] snapshot failed err=%lu (需要管理员权限/目标未运行)\n", GetLastError());
        return 1;
    }

    MODULEENTRY32W me = { sizeof(me) };
    int total = 0, suspicious = 0;
    printf("=== loaded modules of pid %lu ===\n", pid);
    if (Module32FirstW(hSnap, &me)) {
        do {
            total++;
            const wchar_t* n = me.szModule;
            bool sus = false;
            for (const wchar_t* p = n; *p; ++p)
                if (p[0]=='h'&&p[1]=='o'&&p[2]=='o'&&p[3]=='k') { sus = true; break; }
            if (wcsstr(n, L"hook") || wcsstr(n, L"proxy") || wcsstr(n, L"gts")) sus = true;
            if (sus) {
                suspicious++;
                printf("  [!!] %-24ls base=0x%llX size=%lu  %ls\n",
                       me.szModule, (unsigned long long)me.modBaseAddr,
                       (unsigned long)me.modBaseSize, me.szExePath);
            }
        } while (Module32NextW(hSnap, &me));
    }
    CloseHandle(hSnap);
    printf("\ntotal modules = %d, suspicious = %d\n", total, suspicious);
    printf("%s\n", suspicious ? "→ DLL 出现在 PEB 模块表（客户端能枚举到）"
                              : "→ 模块表干净（必须靠内存扫描才能发现）");
    return suspicious ? 1 : 0;
}
