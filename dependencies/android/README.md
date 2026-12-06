# Android 依赖缓存

这里保存当前已完成的第三方依赖输入，供新克隆恢复，避免重复访问上游。操作步骤见 [Android guide](../../docs/ANDROID-BUILD-GUIDE-zh-CN.md)。

```bash
python3 scripts/android-dependency-cache.py verify
python3 scripts/android-dependency-cache.py restore
```

`manifest.json` 记录每个目标、SHA-256、大小和分片。普通 Git 跟踪 `*.partNNN`，每片最多 40 MiB，无需 Git LFS。恢复先验证整个缓存，再用安全 tar 提取；已有目标保留。

包括：已完成且匹配固定哈希的第三方源码包；SDL3 / DXVK / sse2neon 固定检出（含用于提交和补丁检测的 Git 元数据）；完成的 Android install 前缀；protobuf / Crypto++ 静态库；V8 原始输入和链接目录副本。上游许可证保留在源码包、检出或安装目录中。V8 是用户提供的 6.6.346 预编译输入，其来源为仓库工作区 `libV8/`，无本轮源码重建凭据。

这是**不完整的阶段快照**：`complete: false`。不含未完成下载、游戏资源、引擎动态库、APK、SDK/NDK、日志、密钥。V8 仍只有 4 KiB LOAD 对齐，不能通过最终 16 KiB 验包。

导出环境是 Termux ARM64 / NDK r28c / Android API 30。安装元数据可能包含原机器绝对前缀，迁移后应从已缓存源码重建以更新元数据。不要在下载、编译或安装依赖的同时执行 export，也不要在构建中执行 restore。

维护命令：`python3 scripts/android-dependency-cache.py export`。提交前执行 verify 并检查清单变更；任何新增快照均需确认版本、ABI、上游许可证及构建状态。固定下载来源目前由 `scripts/fetch-ohos-dependency-sources.py` 维护，供 Android 和 OHOS 共用。
