# 项目约定

## 目标

- Clang / Linux 离线基线已通过；当前推进 Android ARM64 移植，保持 Linux 可运行。
- Android 启动器使用 SDL3，渲染采用 native DXVK / D3D9 → Vulkan；资源根目录固定为 `/storage/emulated/0/Games/CSGO`。

## 环境

- 当前 Android 构建宿主为 Termux ARM64，直接执行工具，不进入 Distrobox。历史 SteamOS 桌面流程才使用 `distrobox enter -n dev -- …`。
- Android 使用 `ANDROID_NDK_ROOT`、`ANDROID_SDK_ROOT`；本轮为 NDK r28c / API 30 / SDK platform 36 / Build Tools 36.1.0，NDK 必须提供可运行的 linux-arm64 工具链。
- 保留容器名：`dev` 为 Arch 主环境；`dev-ubuntu-22-04` 为 glibc 2.35 基线；`dev-debian-12` / `dev-fedora-43` 分别用于 deb / rpm 验收。

## 常用入口

- [构建](scripts/build-linux.sh)：`bash scripts/build-linux.sh`。
- [离线运行](scripts/run-linux.sh)：`bash scripts/run-linux.sh +map de_dust2`。运行目录与构建产物分别在忽略的 `runtime/`、`game/`；游戏运行时不要覆盖运行库。
- [控制台回归](scripts/test-netconsole.py)：用法见 [Linux 构建与运行](docs/linux-build.md)。
- [Android 构建 guide](../docs/ANDROID-BUILD-GUIDE-zh-CN.md)：当前命令与验证范围；依赖恢复用 `restore-deps`，文本依赖用 `text-deps all`。
- [Android 入口](scripts/build-android.sh)：`engine / native / install / run / console / diagnose / symbolize`；`BUILD_CONFIG=debug|release` 隔离产物到 `runtime/android/<配置>/`。Debug 支持 `run +map de_dust2` 和 `console 'status'`。当前默认启动真实引擎；历史客户端/服务端链接记录不代表本轮完整构建通过，完整引擎和 V8 16 KiB 对齐已通过，当前适配 Mali-G57 / Vulkan 1.1 的 DXVK 后端，设备地图运行待验收。
- [Android 可行性与计划](docs/android-port-plan.md)：依赖、加载路径及分阶段验收的唯一计划入口。

## 保持简洁

优先更新现有文档和脚本。内容失效、被替代或不再使用时，删除对应文件，并同步删除本文件及其他文档中的链接；不要积累重复指南、临时脚本和逐轮工作日志。临时产物放忽略目录或 `/tmp`。本文件只保留目标、环境与入口。
