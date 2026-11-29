<div align="center">

# Game-TCP-Speed v3.1.5

### Windows 进程级 TCP 游戏加速工具（无需 TUN 虚拟网卡 / 不改写系统网关）
*(纯经典 Win32 API + GDI 双语版，单文件 336 KB 静态自包含零运行时依赖，内存仅 3~5 MB)*

[![Release](https://img.shields.io/badge/Release-v3.1.5-blue?style=flat-square)](https://github.com/fun3588/game-tcp-speed/releases)
[![Language](https://img.shields.io/badge/Language-Pure%20C%2B%2B%20%7C%20Win32%20API-00599C?style=flat-square)](c/)
[![UI](https://img.shields.io/badge/UI-Pure%20Win32%20%7C%20GDI%20(Bilingual)-brightgreen?style=flat-square)](c/gui/)
[![Size](https://img.shields.io/badge/Size-336%20KB-success?style=flat-square)](bin/v3.1/)
[![RAM](https://img.shields.io/badge/RAM-3--5%20MB-success?style=flat-square)](README.md)
[![Hook](https://img.shields.io/badge/Hook-MinHook%20x64%20(Minimal%20Connect)-orange?style=flat-square)](c/)
[![Core](https://img.shields.io/badge/Core-Sing--box%20v1.14.2-E65C00?style=flat-square&logo=box)](Sing-box/)
[![Platform](https://img.shields.io/badge/Platform-Windows%2010%20%7C%2011%20x64-blue?style=flat-square&logo=windows)](README.md)
[![License](https://img.shields.io/badge/License-MIT-yellow?style=flat-square)](LICENSE)

[工作原理](#-工作原理与架构) •
[v3.1.5 更新](#-v315-更新-手动映射注入突破受保护客户端) •
[快速开始](#-快速开始) •
[技术要点](#-技术要点与排查记录) •
[目录结构](#-项目目录结构) •
[English Documentation](#-english-documentation)

</div>

---

## 🇨🇳 中文说明

### 项目背景

跨国网络游戏（如魔兽世界海外私服/官服、最终幻想14、暗黑破坏神等）的服务器多位于欧洲或北美。国内宽带直连时容易遇到延迟抖动、丢包或骨干网 TCP RST 阻断，导致登录失败或频繁掉线。

市面上常见的加速方案多依赖 TUN/TAP 虚拟网卡改写全局网关，这在实际使用中有几个典型痛点：
- 改写系统路由表，容易与本地开发环境（Docker、WSL2、Hyper-V）、公司 VPN 或现有代理工具冲突；
- 部分私服依赖第三方定制登录器（如 `FirestormLauncher.exe`）启动游戏主程序，商业加速器容易漏掉目标进程；
- 某些底层驱动会在本地代答 TCP SYN，显示虚假低延迟，但实际游戏依然丢包；
- 许多加速客户端依赖庞大的 Electron / WebView2 / WPF 框架，动辄吃掉数百兆系统内存。

本项目采用**用户态 Winsock API 行内拦截（Inline Hook）**，只针对指定游戏进程（默认 `WoW*Firestorm*.exe`，`*` 为通配符，自动跟随 11.2.5 / 12.0.7 等版本更名）拦截并重定向 TCP 连接，不安装虚拟网卡，不修改系统路由表。配合 AnyTLS + Reality 纯净流式传输，在不影响系统其他网络应用的前提下改善游戏连接质量。

---

### 🆕 v3.1.5 更新 (手动映射注入：突破受保护客户端)

v3.1.4 的通配符已能正确选中新版客户端，但注入仍会失败。排查结论（全部实测）：WoW 12.0.7 的主 exe 只导入一个 39 MB 的商业保护壳 `Wow_loader.dll`，它在进程初始化阶段做了**两层拦截**——

- 未签名模块经 `LoadLibrary` 加载一律返回 `NULL`（微软签名的系统 DLL 任意目录都能进，暴雪自家 DigiCert EV 签名的 DLL 也被拒）；
- `CreateRemoteThread` 的起始地址若不在已加载模块内，线程会被静默吞掉（返回 0、代码一条不执行），而 `QueueUserAPC` 投递同一地址可以正常执行。

1. **🧩 手动映射注入器（`c/gui/manual_map.cpp`，v3.1.5 新增）**：
   - 自行完成 PE 加载：展开节表 → 应用 `DIR64` 基址重定位 → 解析导入并按「目标模块基址 + 导出 RVA」换算地址（规避两进程 ASLR 差异，`api-ms-win-crt-*` 转发到 `ucrtbase.dll`）→ 分配 TLS 槽位 → 一次性写入目标；
   - 全程不经过 Windows 加载器，那层模块签名校验根本不会被触发。
2. **🪝 APC 初始化（v3.1.5 新增）**：
   - `GTS_Init` 优先走远线程（普通进程最干净）；远线程被吞时自动改用 APC 投递到宿主全部线程，并用上下文里的 `done` 标志确认代码真的执行了（避免把「被拦」误判成成功）；
   - 多个 APC 同时到达时以原子抢占保证初始化只执行一次——并发跑 `_CRT_INIT` 会直接打死宿主进程（第一次实测就崩过）。
3. **🧵 MinHook 关闭线程冻结（`MINHOOK_NO_FREEZE`，v3.1.5 新增）**：
   - 受保护进程里 MinHook 原本的 `Freeze()`（逐个 `SuspendThread` 全部线程）会让注入线程挂死；本项目将 vendored MinHook 的冻结逻辑改为可关闭，直接改字节；
   - 普通进程无此问题，但统一走新路径以保持行为一致。
4. **🧷 静态 TLS 动态化（v3.1.5）**：
   - `thread_local` 重入标记改为 `TlsAlloc` 动态槽位。手动映射的镜像没有加载器代为初始化静态 TLS，游戏线程一进 `HookedConnect` 就会踩空指针，这是原方案必崩的雷。
5. **🧭 注入入口补跑 PE 入口点（v3.1.5）**：
   - 手动映射必须自己调用镜像入口点，否则 CRT 与 C++ 静态初始化不执行（实测表现为 `0xC0000094` 整数除零崩溃）。

---

### 🔧 v3.1.5 后续修复：绕过 `0x1100 检测到不受支持的软件`（2026-11-30 实测）

手动映射能让 DLL 加载成功、隧道也能建立，但客户端在**进入世界前**仍会自杀退出，弹窗写明
`0x1100 检测到不受支持的软件`，并直接列出 `hook_proxy.dll` 的绝对路径。排查结论：

| 注入方式 | 是否进 PEB 模块表 | 客户端反应 |
|---|---|---|
| `LoadLibraryW` | 是 | 枚举到未签名模块 → `INTERNAL_ERROR 0x1100` 结束进程 |
| 手动映射 + 擦 PE 头 | 否 | 正常，无任何提示 |

崩溃报告里的硬证据（`Errors\2026-11-30_01.56.44_Crash_40908.txt`）：

```text
Exception: 0xC00000E5 (EXCEPTION_INTERNAL_ERROR) ... 0x0000000000001100
栈：KERNELBASE(RaiseException) ← Wow_loader.dll ← KERNEL32 ← ntdll
第 2375 行：Module [hook_proxy.dll] (284.00K)      ← 出现在模块表里
```

1. **🧹 初始化后擦除 PE 头（`c/gui/manual_map.cpp`）**
   - `GTS_Init` 与 TLS 回调跑完后，把 `SizeOfHeaders` 那一段（DOS 头 + NT 头）整块清零，
     内存里再搜不到 `MZ` / `PE\0\0` 特征；
   - 失败只记日志不返回 false——擦头是加固项，不影响功能。
2. **🚫 `InjectDllByPid` 一律先手动映射，不再优先 LoadLibrary**
   - 原逻辑「先试 LoadLibrary，失败再手动映射」在 12.0.7 上会制造假成功：
     只要 LoadLibrary 返回非 0，DLL 就进了模块表，随后必然被枚举并踢人；
   - 现在把顺序倒过来：手动映射为主，仅在其失败时才回退 LoadLibrary（供非保护进程使用）。
3. **🔬 附带三个诊断小工具（`c/tools_src/`）**
   - `mm_inject.exe <pid> <dll> [map|loadlib]`：A/B 对比两种注入方式；
   - `listmods.exe <pid>`：列模块表，确认目标 DLL 是否暴露；
   - `verifymap.exe <pid> [base]`：验证 PE 头是否擦除，并全进程扫描 `MEM_PRIVATE` 可执行区里的 `MZ` 残留。

实测结论（同一客户端 build 68974）：

```text
LoadLibrary  → hmodule=0x0 REJECTED；历史上强灌成功的那次，8285 连上后 15 秒崩 0x1100
手动映射     → PE 头 MZ/PE 全部 ERASED，全进程 MZ-in-private-executable regions = 0，
               模块表 suspicious = 0，进世界后连续在线 12+ 分钟无新崩溃文件
```

进世界后的在线证据（`Get-NetTCPConnection` + `WTF` 写入时间）：

```text
游戏进程 -> 127.0.0.1:58588   Established (2 条，持续 12+ 分钟)
sing-box -> <NODE_IP>:<ANYTLS_PORT>  Established
WTF\Config.wtf / Blizzard_*.lua 在进入世界那一刻被写入
Errors 目录近 30 分钟新增崩溃文件数 = 0
```

---

### 🆕 v3.1.4 更新 (目标进程通配符匹配)

游戏本体随版本更新会改名（`WoW 11.2.5 - Firestorm.exe` → `WoW 12.0.7 - Firestorm.exe`），旧版用 `_wcsicmp` 做**全名精确比对**，游戏一升级加速器就静默失效、日志只提示"未检测到进程"。

1. **🎯 目标进程支持 `*` 通配符（v3.1.4 新增）**：
   - 在 `launcher_gui.cpp` 内实现大小写不敏感的 `WildcardMatchI()`，默认目标由 `WoW 11.2.5 - Firestorm.exe` 改为 **`WoW*Firestorm*.exe`**；
   - 一次覆盖 `11.2.5 / 12.0.7 / 12.0.8 / 12.1.x` 乃至 `WoWClassic 1.15 - Firestorm.exe` 等后续版本，**游戏再改名也不必改代码重编译**；
   - 自动注入（200ms 轮询）与一键卸载共用同一套匹配逻辑，注入/卸载行为始终对称。
2. **🧭 未命中时日志可直接定位（v3.1.4 新增）**：
   - 匹配数为 0 时日志会回显当前目标表达式并提示支持 `*`，不再只报一句"未检测到进程"；
   - 例：`未检测到匹配 "WoW*Firestorm*.exe" 的进程；支持 * 通配符，例如 WoW*Firestorm*.exe`。
3. **🔍 误伤防护（已验证）**：
   - `FirestormLauncher.exe`、`FirestormAgent.exe` 不含 `WoW` 前缀，不会被通配符误注入；`WoW 12.0.7 - Firestorm.exe.bak` 这类后缀残留也不会命中。

---

### 🌟 v3.1.3 重大升级 (常驻防崩版 / 模块钉住 + Drain 屏障)

在 v3.1.2 极简纯净 Hook 架构之上，**v3.1.3 补齐了卸载期的最后一处崩溃面**，至此注入—运行—卸载全生命周期无崩溃：

1. **🛡️ 卸载期零崩溃（Module Pinning + Drain Barrier，v3.1.3 新增）**：
   - 注入完成后对 `hook_proxy.dll` 执行**模块钉住**（固定模块句柄并持有引用），杜绝游戏侧或第三方工具提前 `FreeLibrary` 导致的代码页失效；
   - 卸载前插入 **Drain 屏障**：先置位停止标志，再排空所有仍在飞行中的 `connect` 调用，最后才还原原始字节，避免还原瞬间仍有线程跳入跳板代码触发 `ERROR #132 ACCESS_VIOLATION`；
   - 卸载日志输出 Drain 实际耗时（单位 ms），异常线程滞留时可据此定位。
2. **⚡ 极简纯净 Hook 架构（Minimal Pure Hook，v3.1.2）**：
   - 彻底剥离 `closesocket`、`ioctlsocket`、`WSAEventSelect` 与 `WSAAsyncSelect` 辅助钩子，彻底删除内部 `g_SocketMap` 上下文与跨线程锁争用；
   - **整个 DLL 仅挂钩 `connect` 与 `WSAConnect`**，在连接建立的最初一瞬间打通 Socks5 专线；
   - 连接完成后，后续所有数据收发、过图销毁、句柄关闭与事件调度 **100% 走 Windows 原生系统代码**，Hook 模块在游戏运行时处于完全静止状态，实现绝对的零干扰！
3. **💥 彻底根除过图崩溃（ERROR #132 ACCESS_VIOLATION 根治，v3.1.1 ~ v3.1.2）**：
   - 彻底废除使用 MinHook 对 `mswsock!ConnectEx` 的汇编机器码行内篡改，消除了 Win11 下因 **RIP 相对寻址指令搬迁失真** 导致的跳板内存不可读异常（`0x000001f843ea7ef5`）；
   - 所有完成端口扩展函数查询 100% 直通 Windows 原生网络协议栈，进出副本地图传送门零崩溃。
4. **🛡️ IPv6 强制回退防封保护**：
   - 国内宽带已普及原生 IPv6，魔兽世界客户端若解析到 AAAA 记录会默认发起 IPv6 连接并绕过代理走原生直连；
   - 导致严重后果：“登录认证走 IPv4 专线，世界服走国内原生 IPv6 直连”，私服检测到 IP 不一致判定多 IP 异常并强制断开（`WOW51900319`）；
   - **v3.1.1 引入内核级 `AF_INET6` 拒绝**，主动返回 `WSAEAFNOSUPPORT`，迫使魔兽世界客户端网络库遵循标准平滑回退到 IPv4 专线，彻底消除漏包与双栈 IP 漂移。
5. **🔒 前置就绪锁 (Pre-flight Readiness Lock)**：
   - 彻底解决多开瞬间游戏进程发包抢跑问题；
   - 启动器在 Sing-box 核心启动后，通过高频 TCP 探针握手验证，**确认本地端口处于真实监听状态后才开放注入**；
   - 将多开自动监控轮询从 400ms 压至 200ms，确保多开登录器瞬间拉起多个账号时，所有进程在发出首个网络包前均已被完整注入接管。
6. **🎮 私服端口全兼容与精准 CDN 放行**：
   - 解除原先一刀切屏蔽 `8080` 的限制，全面支持采用 8080 作为世界服/认证网关的各版本魔兽私服；
   - 仅针对真正导致贴图解码崩溃的 CDN 资源（`146.59.238.42:80` 及 HTTP 80）实施精准直连放行，兼顾防 `funcs.cpp Out of Memory` 崩溃与私服各端口全面加速。
7. **🔄 真正的无损平滑降级直连**：
   - 消除连接本地代理失败后对同一 socket 二次 connect 引发的 Winsock `WSAEINVAL (10022)` 规范崩溃；
   - 在发起连接前对本地代理核心执行存活探针，若核心未运行，套接字在首次尝试即直接走原生直连，符合 Winsock 状态机标准。
8. **纯经典 Win32 API + GDI 双语客户端**：
   - 客户端体积 **336 KB**（静态链接 libstdc++/libgcc/winpthread，零外部运行时依赖），运行时内存仅 **3 MB ~ 5 MB**，启动耗时 `< 0.01 秒`，支持中英双语瞬间热切换；
   - 支持已运行游戏免重启接管与一键卸载恢复直连。
   - 新增【💾 保存订阅配置】按钮，自动将订阅及端口配置持久化保存至 `subscription.ini`，下次启动自动恢复；
   - 运行时自动检测端口冲突并智能分配高位可用端口。

---

### 架构与工作原理

```mermaid
flowchart TD
    subgraph UI_Layer["纯经典 Win32 极速客户端 (内存 3~5 MB / 单文件 336 KB)"]
        Win32App["GameTcpSpeed.exe\n[纯经典 Win32 API + GDI / 中英双语热切换 / 零外部依赖]"]
    end

    subgraph Hook_Layer["本地专线代理核心 (纯 C++ / 用户态)"]
        HookDLL["hook_proxy.dll\n(MinHook 拦截 connect + WSAConnect)"]
        SingBox["Sing-box 核心\n(动态随机端口监听)"]
        Config["proxy_config.ini / subscription.ini\n(端口与订阅持久化)"]
    end

    subgraph Game_Process["游戏主程序宿主"]
        GameRunning["已在运行中的游戏 / 新启动游戏\n(WoW*Firestorm*.exe)"]
    end

    subgraph Uplink["海外专线隧道"]
        AnyTLS["AnyTLS + Reality\n(标准 TCP 隧道直连 / 去除 Padding 填充)"]
        RemoteServer["Firestorm 世界服务器\n(141.95.207.63:8285 / 1119)"]
    end

    Win32App -->|1. 动态端口调度 & 写入 INI| SingBox
    Win32App -->|2. 远程安全注入 / 实时免重启接管| HookDLL
    HookDLL -.->|行内挂钩 / connect + WSAConnect| GameRunning
    GameRunning -->|TCP connect / WSAConnect| HookDLL
    HookDLL -->|Socks5 握手重定向| SingBox
    SingBox -->|AnyTLS 隧道| AnyTLS
    AnyTLS -->|交付数据| RemoteServer
```

---

### 快速开始

#### 运行 v3.1.4 客户端
双击运行根目录下的：
```text
启动加速器.bat
```
或直接运行：
```text
bin\v3.1\GameTcpSpeed.exe
```
* **特点**：单文件 336 KB、静态自包含零运行时依赖，内存仅 3~5 MB，秒开，原生中英文一键切换，支持游戏免重启接管与一键卸载恢复直连。

#### 游戏注入与加速流程：
1. **若游戏尚未启动**：点击【🚀 开启自动监控注入】，随后启动游戏登录器，程序将在毫秒级完成自动注入；
2. **若游戏已经在运行中**：无需退出游戏，直接点击【⚡ 立即接管已运行游戏】，程序将通过 `connect` / `WSAConnect` 行内钩子平滑接管后续所有世界服网络连接；
3. **若需恢复直连**：点击【🛑 一键卸载 / 恢复直连】，程序将从游戏中干净弹出 Hook 模块，即刻恢复直连。

#### 从源码构建
本仓库不依赖 PowerShell，构建链为纯批处理（`.bat`）。双击根目录下的：
```text
build_all.bat
```
脚本将先调用 `c\build.bat` 编译 C 模块，再自动打包至 `bin\v3.1`。

* **前置依赖**：`cmake`、`ninja`、`g++`（MinGW-w64 x64 / UCRT）需已加入 PATH；
* 仅编译底层模块时可单独运行 `c\build.bat`。

---

### 🔬 核心技术攻坚与深坑排查记录 (Troubleshooting & Engineering Post-Mortem)

在魔兽世界 11.2.5 进程级加速与多开实战中，我们攻克了多个传统代理工具极易触发的底层死穴（详细技术复盘详见 [魔兽世界11.2.5与多开底层网络排查复盘.md](docs/魔兽世界11.2.5与多开底层网络排查复盘.md)）：

1. **彻底根除 CDN 贴图导致伪装内存溢出崩溃（`funcs.cpp Out of Memory`）**：
   - **痛点**：魔兽 11.2.5 集成 libcurl 并发向 CDN（`146.59.238.42:80`）流式拉取贴图与密钥，旧版无差别代理 80 端口导致 libcurl 非阻塞时序紊乱报错 `cdn hosts exhausted`，BLP 贴图解码器读取空数据直接引发 `ERROR #8: Out of Memory` 闪退；
   - **方案**：引入 `ShouldAccelerate` 智能白名单，**绝对放行 HTTP 80 与 HTTPS 443**，CDN 贴图走原生公网直连满速加载，精准加速 `1119`、`3724` 与世界服 `8285/8286` 核心端口。
2. **彻底解决多开在选人界面卡顿断开（`WOW51900319`）**：
   - **痛点**：MSDN 明确规定二次调用 `WSAEventSelect` 会彻底清空套接字内部网络事件记录。旧版 Hook 在握手后二次调用该函数，**抹除了内核的 `FD_WRITE` 可写事件**，导致客户端在选人界面误判不可写而迟迟不发角色登录包，30 秒后世界服超时强制切断（报 `WOW51900319`）；
   - **方案**：重构为**基于超时 `select` 驱动的无损握手模式**，完全不改变套接字模式，绝对不二次触碰 `WSAEventSelect`，100% 保留内核事件记录，并开启 `TCP_NODELAY = 1` 消除心跳积压，实现任意多开秒进世界。
3. **修复 ConnectEx 异步 IOCP 黑洞与 WSAEISCONN 脏套接字**（历史项：v3.1.0 及更早；v3.1.1 起已彻底放弃对 `ConnectEx` 的任何钩子，改为原生直通）：
   - 对异步 IOCP `ConnectEx` 放行原生直连，防止异步完成端口因未完成 Socks5 握手而进入协议黑洞；
   - 握手失败分支主动关闭套接字并置位 `WSAECONNREFUSED`，严禁产生脏套接字二次连接。
4. **长生命周期内存治理与 PID 复用防漏注入**：
   - 自动监控轮询中增加已退出进程死 PID 自动清除，完美应对游戏重启与 PID 复用；
   - 早期版本曾通过挂钩 `closesocket` 清理 `SocketContext` 防止多开挂机内存泄漏，**v3.1.2 起该钩子与上下文表已整体移除**，由「零上下文 + 仅钩 connect」架构从根上消除泄漏面。
5. **彻底根除卸载期崩溃（`ERROR #132` on unload，v3.1.3）**：
   - **痛点**：Hook 模块在游戏运行期被卸载时，若仍有线程停留在跳板代码页，或模块句柄被提前释放，还原原始字节的瞬间即触发非法指令/非法读取，游戏以 `ERROR #132` 直接退出；
   - **方案**：注入后对 `hook_proxy.dll` 执行**模块钉住**防止提前 `FreeLibrary`，卸载前以 **Drain 屏障** 排空所有飞行中的 `connect` 调用，确认无活动线程后再还原字节，并输出 Drain 耗时日志供现场诊断。

---

### 目录结构

```text
game-tcp-speed/
├── bin/v3.1/                         # v3.1 完整自闭环打包发布目录
│   ├── GameTcpSpeed.exe              # 纯经典 Win32 API + GDI 主程序 (336 KB, 内存 3~5MB)
│   ├── hook_proxy.dll                # 底层 Winsock 拦截模块 (手动映射注入 / IPv6回退 / 热卸载)
│   ├── proxy_config.ini              # 注入时的本地代理端口与开关
│   └── subscription.ini              # 订阅与本地端口持久化
│
├── c/                                # 纯 C/C++ 底层模块与 Win32 源码
│   ├── gui/launcher_gui.cpp          # Win32 原生双语客户端源码
│   ├── gui/manual_map.cpp            # 手动映射注入器（含 PE 头擦除）
│   ├── dll/hook_proxy.cpp            # MinHook 行内拦截核心源码
│   ├── tools_src/                    # 诊断工具源码（mm_inject / listmods / verifymap）
│   ├── minhook/                      # MinHook 依赖
│   ├── build.bat                     # C++ 一键编译脚本 (CMake + Ninja)
│   └── CMakeLists.txt                # CMake 构建配置文件
│
├── Sing-box/                         # 唯一的 Sing-box 核心与节点配置（GUI 自动向上一级查找，不再在 bin/ 下放副本）
├── docs/                             # 技术复盘与实测记录
│   ├── manual-map-0x1100-fix.md      # 手动映射 + 擦 PE 头修复 0x1100 的完整实测
│   └── ...                           # 历史复盘 / 运维记录
├── build_all.bat                     # 一键全栈构建打包脚本 (编译并输出至 bin/v3.1)
├── 启动加速器.bat                    # 双击启动 GUI
├── README.md                         # 本文档
└── setupAnytls.md                    # AnyTLS 服务端部署参考
```

---

## 🇺🇸 English Documentation

### Background

Cross-border online games frequently suffer from latency spikes, packet loss, or TCP RST connection resets due to international routing bottlenecks. 

Conventional accelerators rely on TUN/TAP virtual network adapters to hijack default system routing, which often conflicts with local developer environments (Docker, WSL2, corporate VPNs). 

**Game-TCP-Speed** uses **user-mode Winsock Inline Hooking** to intercept and accelerate only designated game executables (default target `WoW*Firestorm*.exe`, where `*` is a wildcard so version renames such as 11.2.5 → 12.0.7 need no rebuild) without creating virtual network adapters or altering system routing tables. Combined with AnyTLS + Reality streaming, it provides seamless latency optimization.

### Key Features in v3.1.5 (Pure Win32 API + GDI Bilingual Edition)

- **Manual-Map Injection (v3.1.5)**: Modern protected clients (WoW 12.0.7's `Wow_loader.dll`) reject unsigned modules via `LoadLibrary` and silently swallow remote threads whose start address is outside any loaded module. v3.1.5 maps the DLL itself (relocations, imports incl. `api-ms-win-crt-*` -> `ucrtbase`, TLS index), initializes through `QueueUserAPC`, and calls the PE entry point so the CRT runs.
- **No Thread Freezing (`MINHOOK_NO_FREEZE`, v3.1.5)**: vendored MinHook no longer suspends every thread when patching - the freeze dead-locked the injector inside protected processes.
- **Wildcard Target Matching (v3.1.4)**: The target process now supports case-insensitive `*` wildcards via `WildcardMatchI()`. The default `WoW*Firestorm*.exe` keeps working across game client renames (11.2.5 / 12.0.7 / 12.0.8 / 12.1.x) without recompiling, while `FirestormLauncher.exe` / `FirestormAgent.exe` are never mis-targeted.
- **Diagnosable Misses (v3.1.4)**: When zero processes match, the log echoes the active pattern and reminds the user that `*` is supported, instead of a bare "no running game found".
- **`0x1100` Detection Bypass (follow-up to v3.1.5)**: `LoadLibrary` injection puts the DLL into the PEB module list, which is exactly what the new client enumerates before entering the world — it then aborts with `0x1100 Unsupported software`. The injector now always manual-maps first (LoadLibrary only as a fallback) and wipes the PE headers right after `GTS_Init`, so the image leaves no `MZ` / `PE\0\0` signature in private executable memory. Verified on build 68974: module list clean, `MZ-in-private-executable regions = 0`, 12+ minutes in-world with zero new crash files.

- **Unload-Time Crash Immunity (v3.1.3)**: The injected module is pinned to prevent premature `FreeLibrary`, and a drain barrier quiesces every in-flight `connect` call before original bytes are restored, eliminating `ERROR #132` crashes on live unhook. Drain duration is written to the log for field diagnosis.
- **Minimal Pure Hook Architecture (v3.1.2)**: Hooks **only** `connect` and `WSAConnect`. Auxiliary hooks (`closesocket`, `ioctlsocket`, `WSAEventSelect`, `WSAAsyncSelect`), socket context maps and cross-thread locks are removed entirely — socket lifecycles flow 100% through native Windows code.
- **Pure Win32 Zero-Overhead Architecture**: Strictly no WebView2, Electron, or heavy .NET CLR dependencies. Built purely with native **Win32 API + GDI**. Executable size is **336 KB** (statically linked, zero runtime dependencies), consumes merely **3 ~ 5 MB RAM**, and starts instantly in `< 0.01s`.
- **World Transfer Crash Elimination**: Removed MinHook assembly trampolining on `mswsock!ConnectEx`. Eliminates Windows 11 RIP-relative relocation memory read faults (`0x000001f843ea7ef5`), ensuring 100% crash immunity during rapid dungeon portal zone transitions.
- **IPv6 Fallback Defense**: Rejects `AF_INET6` connections to force client fallbacks to IPv4 proxy tunnel, eliminating dual-stack packet leakage and multi-IP disconnects (`WOW51900319`).
- **Pre-flight Readiness Lock**: Launcher verifies proxy port listening state before triggering injection, preventing race-condition direct leaks during multi-boxing.
- **Private Server Full Compatibility**: Unblocks port 8080 and other private server custom world ports while keeping CDN texture assets (port 80) direct to avoid `funcs.cpp Out of Memory` crashes.
- **Graceful Zero-Crash Fallback**: Conforms strictly to Winsock state standards, directly routing to host if the proxy core is offline without corrupted socket reuse (`WSAEINVAL 10022`).
- **Instant Bilingual Toggle**: Switch between Simplified Chinese and English via the top-right button in less than 1 millisecond.
- **Live Takeover & Clean Hot Unload**: Hooks standard `connect` and `WSAConnect` APIs. Accelerate live running games without restarts; clean `FreeLibrary` hot-eject restores direct connection instantly.
- **Game Directory Auto-Detection & Physical RTT**: Automatically detects local game installs (`WTF\Config.wtf`), extracting endpoints and performing genuine host-to-server physical RTT benchmarks.
- **Subscription Persistence & Port Isolation**: Save and restore subscription configs (`subscription.ini`) with custom high-port mapping.

### Build & Run

- Build: run `build_all.bat` (or `c\build.bat` for the C module alone). Requires `cmake`, `ninja` and `g++` (MinGW-w64 x64 / UCRT) on PATH. No PowerShell scripts are used.
- Launch: Double-click `启动加速器.bat` or `bin\v3.1\GameTcpSpeed.exe`
