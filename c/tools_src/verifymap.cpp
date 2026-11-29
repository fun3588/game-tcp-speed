#include <windows.h>
#include <stdio.h>
#include <tlhelp32.h>
#include <string>

// 验证手动映射后目标进程里的镜像头是否已被擦除
// 同时扫一遍目标进程所有 MEM_PRIVATE 可执行区，看还有没有残留的 MZ/PE 特征
int wmain(int argc, wchar_t** argv) {
    DWORD pid = 0;
    if (argc >= 2) pid = (DWORD)_wtoi(argv[1]);
    if (!pid) { printf("usage: verifymap.exe <pid> [imageBase]\n"); return 2; }

    HANDLE hp = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!hp) { printf("[X] OpenProcess err=%lu\n", GetLastError()); return 1; }

    // 1) 若给了基址，直接读那块镜像的头
    if (argc >= 3) {
        unsigned long long base = 0;
        swscanf_s(argv[2], L"0x%llx", &base);
        unsigned char hdr[0x1000] = {0};
        SIZE_T got = 0;
        if (ReadProcessMemory(hp, (LPCVOID)base, hdr, sizeof(hdr), &got)) {
            bool mz = (hdr[0] == 'M' && hdr[1] == 'Z');
            bool pe = false;
            for (int i = 0; i + 3 < (int)got; ++i)
                if (hdr[i]=='P' && hdr[i+1]=='E' && hdr[i+2]==0 && hdr[i+3]==0) { pe = true; break; }
            printf("[*] image base 0x%llX readable=%zu bytes\n", base, got);
            printf("    MZ signature : %s\n", mz ? "STILL PRESENT (会被扫到)" : "ERASED");
            printf("    PE signature : %s\n", pe ? "STILL PRESENT" : "ERASED");
            printf("    first 16 bytes: ");
            for (int i = 0; i < 16; ++i) printf("%02X ", hdr[i]);
            printf("\n");
        } else {
            printf("[X] ReadProcessMemory at base err=%lu\n", GetLastError());
        }
    }

    // 2) 全进程扫描：找 MEM_PRIVATE 且可执行、且以 MZ 开头的内存块
    printf("\n=== scanning MEM_PRIVATE executable regions for PE images ===\n");
    unsigned long long addr = 0;
    int found = 0;
    while (addr < 0x7FFFFFFF0000ULL) {
        MEMORY_BASIC_INFORMATION mbi = {};
        if (!VirtualQueryEx(hp, (LPCVOID)addr, &mbi, sizeof(mbi))) break;

        bool cand = (mbi.State == MEM_COMMIT)
                 && (mbi.Type == MEM_PRIVATE)
                 && (mbi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ |
                                    PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));

        if (cand && mbi.RegionSize >= 0x1000) {
            unsigned char hdr[2] = {0};
            SIZE_T got = 0;
            if (ReadProcessMemory(hp, mbi.BaseAddress, hdr, 2, &got)
                && got == 2 && hdr[0] == 'M' && hdr[1] == 'Z') {
                found++;
                printf("  [!!] %p size=0x%llX protect=0x%lX  MZ found\n",
                       mbi.BaseAddress, (unsigned long long)mbi.RegionSize, mbi.Protect);
            }
        }
        addr = (unsigned long long)mbi.BaseAddress + mbi.RegionSize;
        if (mbi.RegionSize == 0) break;
    }
    printf("\nMZ-in-private-executable regions = %d\n", found);
    printf("%s\n", found ? "→ 仍有可被内存扫描发现的手动映射镜像"
                        : "→ 没有残留的 MZ 私有可执行镜像（扫描面向量已关闭）");

    CloseHandle(hp);
    return found ? 1 : 0;
}
