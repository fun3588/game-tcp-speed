# tools_src

诊断/验证用的小工具，配合 `docs/manual-map-0x1100-fix.md` 使用。
默认不参与 `build_all.bat`，需要时手动编译。

```bat
build_tools.bat
```

| 产物 | 用法 |
|---|---|
| `mm_inject.exe` | `mm_inject.exe <pid> <dll路径> [map\|loadlib]` —— A/B 对比两种注入方式 |
| `listmods.exe` | `listmods.exe <pid>` —— 列模块表，看目标 DLL 是否暴露在 PEB |
| `verifymap.exe` | `verifymap.exe <pid> [imageBase]` —— 验证 PE 头擦除 + 全进程扫 MZ |

> 这些 exe 被根目录 `.gitignore` 的 `*.exe` 规则忽略，源码会入库。
