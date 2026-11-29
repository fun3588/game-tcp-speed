# 手动映射注入（B 方案）—— WoW 12.0.7 防 0x1100 检测

## 结论：有效

客户端 `WoW 12.0.7 - Firestorm.exe`（build 68974，2026-11-25）在 `Wow_loader.dll` 接管后
会枚举模块并拒绝未签名模块，报 `0x1100 检测到不受支持的软件`。

**根因不是注入失败，而是走 LoadLibrary 时 DLL 进入了 PEB 模块表。**

| 注入方式 | 模块表可见 | 客户端行为 |
|---|---|---|
| `LoadLibraryW` | 是 | 进世界前枚举到 `hook_proxy.dll` → `0x1100` 结束进程 |
| 手动映射 + 擦 PE 头 | 否 | 正常运行，无检测 |

## 实测证据

### 1. LoadLibrary 会被 loader 直接拒绝

```
> mm_inject.exe <pid> hook_proxy.dll loadlib
[*] LoadLibrary result: wait=0 hmodule=0x0 REJECTED/NULL
```

### 2. 手动映射成功且 PE 头被擦除

```
> mm_inject.exe 33276 hook_proxy.dll map
[+] 手动映射成功 base=0x2DA310000 (PE头已擦除)
    imageBase=0x2DA310000  GTS_Init=+0x23A0  GTS_Shutdown=+0x2810  initExit=0x0
```

### 3. 擦头后内存扫描找不到 PE 镜像

```
> verifymap.exe 33276 0x2DA310000
    MZ signature : ERASED
    PE signature : ERASED
    first 16 bytes: 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00

MZ-in-private-executable regions = 0
→ 没有残留的 MZ 私有可执行镜像（扫描面向量已关闭）
```

### 4. 模块表干净

```
> listmods.exe 33276
total modules = 115, suspicious = 0
→ 模块表干净（必须靠内存扫描才能发现）
```

### 5. 长时间运行无崩溃

```
02:43:36 启动 → 02:44:33 隧道连接 8285 → 02:55 仍在运行（11+ 分钟）
Errors 目录最新崩溃文件仍是 01:56:44 那次（LoadLibrary 注入）
```

对比：LoadLibrary 那次在 8285 连接后 **15 秒** 就崩。

## 代码改动

### `c/gui/manual_map.cpp`

在 `ManualMapDll` 末尾（GTS_Init 跑完之后）擦除 PE 头：

```cpp
const DWORD hdrSize = nt->OptionalHeader.SizeOfHeaders;
std::vector<BYTE> zeros(hdrSize, 0);
VirtualProtectEx(hProcess, remoteBase, hdrSize, PAGE_READWRITE, &oldProt);
WriteProcessMemory(hProcess, remoteBase, zeros.data(), hdrSize, NULL);
VirtualProtectEx(hProcess, remoteBase, hdrSize, oldProt, &restore);
FlushInstructionCache(hProcess, remoteBase, hdrSize);
```

### `c/gui/launcher_gui.cpp` — `InjectDllByPid`

**去掉 LoadLibrary 优先逻辑**，直接手动映射；只有手动映射失败才回退 LoadLibrary：

```cpp
ManualMapResult mm;
BOOL mapped = ManualMapDll(hProcess, dllPath, dllPathAnsi, &mm);
if (mapped) { ... return TRUE; }
// 手动映射失败才回退 LoadLibrary
```

原因：LoadLibrary 一旦成功，DLL 就进模块表，客户端必然枚举到并踢人。
这个分支留着只会制造"加载成功但随后被踢"的假成功。

## 测试工具（`c/tools_src/`）

| 工具 | 用途 |
|---|---|
| `mm_inject.exe <pid> <dll> [map\|loadlib]` | 手动注入，可指定两种模式做 A/B |
| `listmods.exe <pid>` | 列模块表，判断 DLL 是否可见 |
| `verifymap.exe <pid> [base]` | 验证 PE 头是否擦除、扫全进程私有可执行区找 MZ |
| `build_tools.bat` | 一键编译上述三个 |

## 复现步骤

```powershell
# 1. 启动 sing-box（GUI 点【启动 Sing-box】或手动）
# 2. 启动游戏
Start-Process "E:\gamel\midnight\WoW 12.0.7 - Firestorm.exe" -ArgumentList "-launcherlogin"

# 3. 手动注入验证
c\tools_src\mm_inject.exe <pid> E:\code\game-tcp-speed\bin\v3.1\hook_proxy.dll map

# 4. 确认无检测风险
c\tools_src\listmods.exe <pid>
c\tools_src\verifymap.exe <pid>
```

日常使用直接开 GUI 的【开启自动监控】，它会走同一条手动映射路径。

## 限制

- 需要 `PROCESS_VM_WRITE` 等权限；本次测试即使 `SeDebugPrivilege: off` 也能注入，
  因为目标进程与注入器同用户。跨用户/更高完整性级别仍需管理员。
- PE 头擦除后该镜像无法再被当作模块重新定位，卸载只能走 `GTS_Shutdown` 远线程
  （现有 `EjectDllByPid` 已按此实现）。
- 若客户端将来改为扫内存中的节表特征（而非 MZ/PE 头），需再加固；
  当前 build 68974 只认模块表和 MZ 头。
