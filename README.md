# CSGO Android / OHOS 移植工作区

当前在 Termux ARM64 上推进 Android 构建；OHOS 和 Linux 保留独立入口。完整引擎、APK 和真机地图尚未通过本轮验收。

- **构建操作入口：[Android 构建 guide](docs/ANDROID-BUILD-GUIDE-zh-CN.md)**。
- 依赖缓存、版本与校验：[dependencies/android](dependencies/android/README.md)。
- 三平台流程及本轮证据：[构建流程研究](docs/BUILD-FLOW-REVIEW-zh-CN.md)。
- Android 移植计划：[android-port-plan.md](CSGO-Source-Linux-20260928/docs/android-port-plan.md)。
- OHOS / Linux 恢复：[NATIVE-LINUX-BUILD.md](docs/NATIVE-LINUX-BUILD.md)。
- 历史问题与修补记录：根目录 `Android-构建*.md`；用于追溯，当前命令以 guide 为准。

## 目录约定

| 目录 | 用途 |
| --- | --- |
| `CSGO-Source-Linux-20260928/src/` | 引擎源码、VPC 配置、持久 Make 配置 |
| `CSGO-Source-Linux-20260928/scripts/` | Android / Linux 构建、打包、设备操作 |
| `CSGO-Source-Linux-20260928/android/` | Android Java / native 入口及依赖补丁 |
| `scripts/` | 仓库级依赖缓存与 OHOS 工具 |
| `dependencies/android/` | 已校验、可恢复的 Android 依赖快照 |
| `docs/` | 当前 guide、流程分析及历史验证证据 |
| `deps/`、`hap/` | OHOS 依赖与应用工程 |
| `libV8/` | 本机原始 V8 输入；通过缓存保存和恢复 |
| 源码树内 `runtime/`、`game/`、`src/lib/` | 忽略的构建输出；不要手工提交整个目录 |

生成的 `.mak`、对象文件、日志及签名文件不作为持久构建配置。依赖缓存只保存第三方输入和完成的第三方库，不保存引擎 DLL、APK、游戏资源或本地密钥。
