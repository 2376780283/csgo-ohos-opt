# 当前仓库完整构建流程研究

研究基线：Git `be7f3dde12b3c7418ed15e209579e651bfbded4a`。下文流程分析最初来自静态检查；随后已在 Termux ARM64 / NDK r28c / API 30 环境启动实际 Android 构建，阶段结果如下。完整引擎、APK 签名和设备运行尚未验收。

实际构建进展：

- 宿主 VPC、SDL3、DXVK、protobuf 2.5.0、Crypto++ 5.61、Expat 2.5.0 已完成。
- 基础静态库及 16 个引擎动态库已生成：tier0、vstdlib、filesystem_stdio、inputsystem、soundemittersystem、vphysics、localize、vscript、datacache、launcher、materialsystem、studiorender、vaudio_minimp3、shaderapidx9、stdshader_dbg、scenefilecache。逐个核验这些动态库为 AArch64 ELF，LOAD 对齐至少 16 KiB。
- FreeType 已单独完成 NDK 编译和安装，VGUI surface 静态库因缺失 `ft2build.h` 的失败已通过重试解除。原 `make -k` 日志仍保留该历史失败，需要依赖齐全后重新跑完整构建。
- Android CMake 入口已成功链接 `runtime/android/release/build/libcsgo_android.so`，SONAME 一致；这只是入口库成功，不能证明完整游戏可运行。
- 修复了宿主 VPC 的 ARM 参数和链接配置、protobuf 独立源码构建、入口库命名，以及 `V_GetFileExtension` 将父目录 `com.termux` 误判为扩展名的问题。重新生成工程后，`.mak` 扩展名及 protobuf 构建脚本目录均正常。
- Expat 需要 `CMAKE_POLICY_VERSION_MINIMUM=3.5` 兼容本机 CMake 4，已固化到新依赖脚本。mbedTLS 完整历史克隆遇网络重置，依赖拉取已改为固定提交浅拉取。
- 完整引擎 `make -k all-targets` 与其余依赖任务已为本轮 review / 缓存整理暂停，完成的输入保留。日志位于 `CSGO-Source-Linux-20260928/runtime/android/logs/`。当前操作以 [Android 构建 guide](ANDROID-BUILD-GUIDE-zh-CN.md) 为准，仓库入口见 [README](../README.md)。
- 根目录 `libV8/arm64-v8a` 是与头文件匹配的 V8 6.6.346，但 ELF LOAD 对齐仅 4 KiB；最终装配仍要求 16 KiB，尚未解决。未生成可验收 APK。

## 1. 结论与入口选择

仓库包含三条构建路线。最近提交主要修改 Termux/Android，早期 OHOS 成功记录对应的代码已经发生变化，不能直接视为当前提交的验证结果。

| 路线 | 主入口 | 构建宿主/目标 | 当前情况 |
| --- | --- | --- | --- |
| Android | `CSGO-Source-Linux-20260928/scripts/build-android.sh` | 当前硬编码 `linux-arm64` NDK；目标 Android ARM64 | 本轮修复入口命名与宿主 VPC，仍有完整依赖与验包阻塞 |
| OHOS 原生 Linux | 根目录 `scripts/build-ohos-engine.sh` 等 | 恢复脚本要求 Debian 13 x86_64；目标 OHOS ARM64 | 有历史全构建证据，当前共享源码/CMake/V8 已与旧流程不一致 |
| Linux 桌面 | `CSGO-Source-Linux-20260928/scripts/build-linux.sh` | Distrobox `dev`，历史 x86_64/Clang 环境 | 依赖仓库未包含的预编译输入，当前 VPC Makefile 也混入 Termux 配置 |

下文路径以仓库根为起点，`SOURCE=CSGO-Source-Linux-20260928`。Android 命令以 `cd "$SOURCE"` 后执行为例；OHOS 命令在仓库根执行。

## 2. 通用构建模型

```text
宿主工具与 SDK/NDK
  ├─ 宿主 VPC：读取 .vpc/.vgc，生成目标平台 Makefile
  ├─ 宿主 protoc 2.5.0：生成供目标平台编译的 protobuf C++ 文件
  └─ 目标依赖
       ├─ SDL3 + DXVK + sse2neon
       ├─ protobuf / Crypto++ / 网络 / 图像 / XML / OpenSSL
       ├─ Pango / GLib / Cairo / 字体栈
       └─ V8（必须匹配当前头文件与调用 API）
             ↓
  VPC + Make：基础静态库、26 个引擎/游戏共享模块
             ↓
  CMake：SDL_main 入口库及 Vulkan probe
             ↓
  原生库装配与 ELF 依赖检查
       ├─ Android：Java → DEX → aapt2 → ZIP → zipalign → apksigner
       └─ OHOS：ArkTS + NAPI libentry → ohpm/Hvigor → unsigned HAP
             ↓
  匹配版本的完整游戏资源、设备安装、启动与运行验收
```

`.vpc` 与 `src/devtools/makefile_base_posix.mak` 是持久配置；生成的 `.mak` 和带本机绝对路径的工程文件应重新生成。

## 3. Android：环境与阶段

主脚本当前参数：

| 参数 | 当前含义 |
| --- | --- |
| `ANDROID_NDK_ROOT` | NDK 根；代码固定使用 `toolchains/llvm/prebuilt/linux-arm64` |
| `ANDROID_SDK_ROOT` | SDK 根，读取 `build-tools/36.1.0` 与 `platforms/android-36/android.jar` |
| `BUILD_CONFIG` | `release`（默认）或 `debug` |
| `BUILD_JOBS` | 默认 6；根据实际内存调整 |
| API / ABI | 最低 API 30、target 36、arm64-v8a、c++_shared |
| 应用 ID | release 为 `com.csgosource.android`，debug 增加 `.debug` |

需要可在宿主执行的 NDK 编译工具、SDK aapt2/d8/zipalign/apksigner，以及 clang、make、CMake、Ninja、Meson、pkg-config、Python、git、curl、rsync、ripgrep、JDK。SDK 目录存在不代表其中工具可在 Termux 执行。

阶段顺序（先修复下节断点，再按此顺序执行）：

```sh
export ANDROID_NDK_ROOT=/实际/NDK根目录
export ANDROID_SDK_ROOT=/实际/SDK根目录
export BUILD_CONFIG=release BUILD_JOBS=3
bash scripts/build-android.sh deps
bash scripts/build-android.sh foundation
# 准备匹配当前 V8 6.6.346 的 Android 库、文本栈、Expat 与 OpenSSL 输入。
bash scripts/build-android.sh engine
# native 动作还会自动 package 和 verify。
bash scripts/build-android.sh native
```

各阶段的实际行为：

1. `deps`：固定提交下载 SDL3、DXVK，初始化 DXVK 子模块并应用 Android 补丁；CMake 构建 SDL3，Meson 构建 DXVK，安装到 `runtime/android/install/`。
2. `foundation`：获取并修补 sse2neon，构建宿主 VPC，生成基础工程，编译 tier0、tier1、mathlib、interfaces、vstdlib、tier2、vpklib、filesystem_stdio、bitmap、vtf。
3. `engine-deps`：目标 protobuf 2.5.0、Crypto++ 5.61、mbedtls、curl、JPEG8 ABI 的 libjpeg-turbo、FreeType、libpng、Parsifal/Expat 适配层，并提取固定 Steam Audio SDK 中的 Android 库和头文件。
4. `engine`：先自动调用 `engine-deps`；检查 V8/Pango/Cairo/libcrypto_client.a，生成完整工程并编译。无参数完整构建成功后生成 `runtime/android/<配置>/engine-build.json`；指定部分 Make target 不生成完整 receipt。
5. `native`：NDK CMake 编译入口层，然后自动打包与验证。
6. `package`：只重新装配、打包与验证，要求已有匹配当前源码的 engine receipt 和 native 产物。
7. `verify`：检查签名、APK 16 KiB 对齐、原生 ELF 架构/LOAD 对齐/依赖/导出/Build ID。
8. `install`：先 verify，再 `adb install --no-incremental -r`。
9. `sync`：从 `CSGO_RESOURCE_SOURCE`（默认 `runtime/csgo-2019`）同步游戏资源到设备 `/storage/emulated/0/Games/CSGO`。
10. `run`、`console`、`logs`、`diagnose`、`symbolize`：启动、调试和崩溃取证。

`build` 实际执行 `deps → engine（含 engine-deps）→ native → package → verify`；并不自动恢复 V8、文本栈、全部缺失依赖，也不安装或同步游戏资源。基础库可由 engine 的 VPC 依赖图带入，单独 foundation 便于分段定位。

### APK 装配与输出

`android-build-tools.py` 用源码指纹和模块 SHA-256 校验 receipt，再递归收集 `DT_NEEDED`。入口 CMake 缓存和二进制还必须包含当前 package fingerprint。

随后脚本使用 javac 编译项目和 SDL Java 源码，d8 转 DEX，aapt2 编译 Manifest/资源，将 `.so` 无压缩写入 APK，执行 `zipalign -P 16` 与 apksigner。

即使 `BUILD_CONFIG=release`，当前也使用 `runtime/android/debug.keystore` 中的开发密钥签名；配置名不代表发布签名。

| 产物 | 路径（相对 SOURCE） |
| --- | --- |
| 公共/引擎共享库 | `game/bin/androidarm64/<配置>/` |
| 游戏共享库 | `game/csgo/bin/androidarm64/<配置>/` |
| 链接输入 | `src/lib/public/androidarm64/<配置>/`、`src/lib/common/androidarm64/` 等 |
| 入口构建 | `runtime/android/<配置>/build/` |
| 装配清单 | `runtime/android/<配置>/package/assets/build-info.json` |
| 调试符号 | `runtime/android/<配置>/symbols/` |
| APK | `runtime/android/<配置>/csgo-android-<配置>.apk` |

### 当前代码断点

| 位置 | 代码证据与影响 |
| --- | --- |
| `android/CMakeLists.txt` | 定义 `add_library(main SHARED ...)`，默认生成 `libmain.so`；Python stage、verify 及 Java `getLibraries()` 要求 `libcsgo_android.so`。构建和装配约定直接冲突。 |
| `scripts/build-android.sh: build_v8` | 只支持已有 `out/android_arm64/build.ninja` 的 V8 树，固定旧 V8 提交；没有从空目录恢复 V8 的逻辑。当前公共头已是 6.6.346，旧文档仍写 5.8.283，必须统一源码/头/库/API。 |
| `build_engine_deps` | 编译 `parsifal_expat.c` 时使用 prefix 的 expat.h，却没有 Expat 构建步骤。 |
| 文本/加密依赖 | Pango、Cairo、GLib、Fontconfig 等不由 Android 入口自动构建；`libcrypto_client.a`、当前 VPC 的 `-lcrypto` 和 `-lv8_typeinfo_stub` 也没有完整供给步骤。Crypto++ 与 OpenSSL AES API 不可互换。 |
| 宿主 protoc | engine-deps 设置的 PROTOC 路径和 configure 的 `--with-protoc` 路径不同，且没有构建宿主 protoc 的动作；需统一到宿主可执行的 2.5.0。 |
| `src/utils/vpc/Makefile` | CFLAGS 仍含 `-msse -mmmx`，不适合 aarch64；Linux 链接命令硬编码 Termux 库路径与 iconv/android-glob。 |
| VPC 主工程文件 | 已提交的是无扩展名 `src/csgo_android_base`、`src/csgo_android_engine`，含本机绝对路径；脚本要求 `.mak`。历史记录报告过生成器丢扩展名，当前入口未自动处理，需实际验证生成器输出。 |
| Termux shell | 生成工程默认 `/bin/bash`；入口没有自动设置 `LINUX_TOOLS_PATH`，且 Android 脚本首行是 `##!/usr/bin/env bash`。显式 `bash script` 可绕过首行问题。 |
| 共享输出 | debug/release 的主产物部分隔离，但依赖 prefix、部分静态库路径以及 Android/OHOS 的 `src/lib`、`game/*/androidarm64` 路径共享；切换平台不能混用缓存和产物。 |

`Android-构建issue与指南.md` 中 Build Doctor、远程依赖导入等多项内容是提案；不能当成已有命令。两期 patch 总结记录的手工步骤也尚未全部进入主脚本。

## 4. OHOS：历史完整恢复流程及当前限制

历史权威说明为 `docs/NATIVE-LINUX-BUILD.md`，证据为 `docs/build-evidence/native-linux-2026-10-01.json`。该证据标记 base commit `329735f8`，记录当时 26 个引擎模块、92 个打包原生库及未签名 HAP 审计成功。

历史构建顺序：

1. Debian 13 x86_64 预置 Java 21 与基础工具。
2. `scripts/native-linux/bootstrap-host.sh`：下载固定版本、固定哈希的 Debian 工具包，在工作区解包。
3. `scripts/native-linux/install-sdk.sh <官方ZIP>`：校验 CLI 26.0.0.851 的 SHA-256，解包官方 Linux 工具与 SDK。
4. source `scripts/native-linux/sdk-env.sh`：设置 `TOOL_HOME`、`OHOS_SDK`、PATH 等。注意现有脚本还会重设 HOME，使用前应了解该副作用。
5. `build-ohos-engine.sh vpc`。
6. `rebuild-ohos-dependencies.sh all`：恢复固定源码和宿主 protoc，构建 small/base/textstack；包括 OpenSSL、Expat 和完整文本栈。
7. `build-dxvk-ohos-linux.sh`：Meson 交叉构建 OHOS DXVK，安装头文件和运行库。
8. CMake 为 `deps/SDL` 配置 OHOS toolchain、arm64-v8a、共享库和 16 KiB 链接选项，build/install 到 `runtime/ohos/install`。
9. 为旧 VPC include 路径建立 `runtime/android → ohos` 链接；只适用于独立 OHOS 树，已有 Android 构建目录时不能覆盖。
10. `build-ohos-v8.sh`。
11. `build-ohos-engine.sh foundation → engine → native → stage`。
12. `package-ohos-linux.sh`。

`build-ohos-engine.sh all` 仅执行 **vpc + foundation**，不是全流程。`engine-deps` 和 `text-stack` 分支转调新依赖脚本；文件中仍保留未被这些分支使用的旧实现，阅读时以末尾 case 分发为准。

### OHOS 装配与打包

stage 将 26 个引擎模块、libmain、SDL3 双名、DXVK、文本库、真实 V8 三库和 SDK libc++ 复制到 `hap/entry/libs/arm64-v8a`，再运行 `verify-ohos-libs.py`。

该审计检查必需库名、AArch64、Android ELF note、前端导出、V8 API/旧零返回桩特征和基于 SDK 库名集合的 `DT_NEEDED` 闭合。它不是所有未定义符号或真实设备 API 可用性的完整证明，也没有检查所有库的 PT_LOAD 对齐。

Linux 打包脚本将 HAP 工程复制到带标记的隔离目录，去除签名引用、按 SDK 调整 target、在副本增加 versionCode，执行 `ohpm install --all` 和 Hvigor release assembleHap。Hvigor 通过 externalNativeOptions 构建 NAPI `libentry.so`。最后检查 ZIP CRC、解包后的原生库和 SHA-256。

默认输出：

```text
SOURCE/runtime/ohos/hap-project/entry/build/default/outputs/default/entry-default-unsigned.hap
```

原始 `hap/build-profile.json5` 当前仍含 Windows 本机签名配置；隔离打包不会将它用作签名配置。历史说明中“源码包已去除签名”的表述不能代表当前 checkout。

### 当前 OHOS 必须先修复的兼容问题

- V8 脚本固定下载 5.8.283，并 `cmp` 当前头文件；当前已升级为 6.6.346，按代码逻辑会在比较处失败。
- OHOS native 脚本传 `CSGO_OHOS_DEPS`，共享 CMake 只读取 `CSGO_ANDROID_DEPS`；干净配置无法按预期找到 SDL3。
- 共享 CMake 当前链接 `log`，没有恢复 OHOS hilog 选择；不能仅靠 OHOS target triple 完成入口平台适配。
- OHOS 与 Android 共用 VPC、Panorama 源码及 androidarm64 输出。最近引入的 `v8_typeinfo_stub` 等依赖不在原 OHOS 恢复配方中。
- 旧 Windows `SOURCE/scripts/build-ohos.sh` 和根目录 WSL iterate/deploy 脚本保留盘符与 Windows 工具假设，不能当作 Termux/Linux 通用入口。

## 5. 游戏资源与启动链

APK/HAP 都不等于完整游戏资源。Android 的 `sync` 单独同步资源；OHOS HAP 自带 rawfile 种子和 UI，但完整地图/VPK/字体/shader 仍需匹配版本资源。

OHOS 资源维护入口在旧脚本的 `resources` 动作：boot 先复制、overlay 后覆盖，生成 mobile_ui manifest，处理 code.pbin 与字体配置。`package-ohos-linux.sh` 直接使用现有 `hap/entry/src/main/resources/rawfile`，不会自动重做该装配；只改 boot/overlay 后直接 Linux 打包可能仍携带旧资源。旧 resources 动作会重建整个 rawfile，使用前需核对额外许可证等内容。

启动链：

- Android：GameActivity/SDLActivity → 加载 libc++/SDL3/DXVK/入口库 → SDL_main → launcher 的 LauncherMain。
- OHOS：EntryAbility 同步解包种子、设置路径 → Index XComponent/SDL3 → 加载 libmain.so/SDL_main → LauncherMain。

入口库必须导出 SDL_main，launcher 必须导出 LauncherMain；资源布局必须满足 basedir 下的 csgo/gameinfo.txt。

## 6. 当前环境验证与后续顺序

当前宿主为 Termux/Linux aarch64，常用编译工具可找到，但当前源码树没有 `runtime/`、`src/lib/` 或 HAP 预装原生库目录。默认 `/home/deck/Code/Toolchains/...` 不适用于此环境。已定位本机候选工具根：

```sh
export ANDROID_NDK_ROOT=/data/data/com.termux/files/home/toolchains/ndk/android-ndk-r28c
export ANDROID_SDK_ROOT=/data/data/com.termux/files/home/toolchains/android/android-sdk
```

NDK 的 linux-arm64 目录与 android/api-level.h 存在；SDK 的 build-tools/36.1.0、platforms/android-36 存在。这里只确认目录与头文件，尚未验证每个工具的执行能力或版本。

对上述主构建 shell 脚本逐个执行 `bash -n` 只验证语法，不能验证依赖下载、编译、链接和打包。本次没有进行完整构建或运行测试。

建议推进顺序：

1. 确定本次目标平台，用独立 checkout/输出树隔离 Android 与 OHOS。
2. 统一入口库名称和平台 CMake，统一 V8 头文件、实现及 Panorama API。
3. 修复宿主 VPC 的架构参数、shell 路径及生成文件命名，固定宿主 protoc 2.5.0。
4. 补齐 Expat、文本栈、OpenSSL 和 V8 的可重建依赖供给，避免依赖未记录的本机复制。
5. 在干净输出树依次验证 deps/foundation/engine/native/package；保留日志、receipt 和产物哈希。
6. 包审计通过后，再验证匹配资源、设备加载、菜单、进图、触控、音频及稳定性。

历史可编译、静态闭合和 ZIP 校验不能证明当前提交可构建或真机可玩；当前源码状态必须产生自己的构建证据。
