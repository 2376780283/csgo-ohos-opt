# Android ARM64 构建 guide

## 验证范围

本轮环境为 Termux ARM64、NDK r28c、API 30、SDK platform 36 / Build Tools 36.1.0。基础库、16 个引擎动态库和 `libcsgo_android.so` 已构建；完整引擎、APK 和真机运行尚未验收。缓存是阶段快照，不代表完整离线构建已经通过。

已有 V8 6.6.346 与当前头文件匹配，但 LOAD 对齐只有 4 KiB，最终装配要求 16 KiB，必须解决后才能验包。不能关闭校验。

## 工具与环境

安装 bash、Python 3.12+、Clang、make、CMake、Ninja、Meson、pkg-config、Git、curl、rsync、Perl、Java，以及 SDK / NDK。Termux 宿主 VPC 另需 `libiconv` 和 `libandroid-glob`。NDK 必须包含可在当前宿主运行的工具：Termux ARM64 使用 `linux-arm64/bin`，GitHub Ubuntu 使用官方 `linux-x86_64/bin`。脚本按宿主自动选择，也可设置 `ANDROID_NDK_HOST_TAG`。

```bash
export ANDROID_NDK_ROOT="$HOME/toolchains/ndk/android-ndk-r28c"
export ANDROID_SDK_ROOT="$HOME/toolchains/android/android-sdk"
export BUILD_CONFIG=release
export BUILD_JOBS=2
```

下列命令在仓库根执行。宿主 `protoc` 必须可执行且为 2.5.0；默认使用源码树 `src/thirdparty/protobuf-2.5.0/src/protoc`，也可用 `PROTOC` 指定已有宿主程序。脚本将 protobuf 目标编译隔离到 runtime，避免覆盖宿主程序。

## 克隆后恢复依赖

```bash
python3 scripts/android-dependency-cache.py verify
bash CSGO-Source-Linux-20260928/scripts/build-android.sh restore-deps
```

恢复会先校验全部缓存，保留已经存在的目标路径。建议在新克隆执行；若本机已有不完整同名目录，先移到备份目录，再恢复相应输入。不要在运行中的构建上恢复快照。

缓存内的源码包免去已保存部分的再次下载，固定 Git 检出保留提交与本地 Android 补丁。`install` 恢复完成的 SDL3、DXVK、Expat、FreeType，另保存 protobuf / Crypto++ 静态库及 V8 输入。具体内容以 `dependencies/android/manifest.json` 为准。

跨机器恢复后，安装元数据中的前缀可能仍指向导出机器。源码可重用；应重新运行依赖构建以生成当前机器的 pkg-config / CMake 元数据，不能把安装快照当作跨宿主 SDK。

## 分阶段构建

```bash
bash CSGO-Source-Linux-20260928/scripts/build-android.sh deps
bash CSGO-Source-Linux-20260928/scripts/build-android.sh text-deps all
bash CSGO-Source-Linux-20260928/scripts/build-android.sh foundation
bash CSGO-Source-Linux-20260928/scripts/build-android.sh engine
bash CSGO-Source-Linux-20260928/scripts/build-android.sh native
```

- `deps`：SDL3、DXVK；`foundation` 也依赖它们的头文件。
- `text-deps all`：Expat、OpenSSL、字体与文本栈；亦可选择 `expat`、`openssl` 或 `textstack`。
- `engine`：先构建 protobuf、Crypto++、网络/图像/XML/Steam Audio 依赖，再生成 VPC 工程并编译完整引擎；全部通过后写构建凭据。传模块参数只编译选定模块，不生成完整凭据。
- `native`：构建入口库，然后装配、签名和验证 APK。因此缺失完整引擎凭据时失败是预期行为。

统一入口为 `bash CSGO-Source-Linux-20260928/scripts/build-android.sh build`，顺序为 deps → text-deps → engine → native → package → verify。当前仍有下述阻塞，不能承诺这条命令已完整通过。

产物：`CSGO-Source-Linux-20260928/runtime/android/<配置>/csgo-android-<配置>.apk`。release 当前也使用本地开发签名，不能直接视为发布包。配置切换使用 `BUILD_CONFIG=debug|release`；禁止混用不同配置的构建凭据。

## 当前未完成项

- 缓存不包含尚未下载完成的 OpenSSL、Cairo、GVDB、proxy-libintl 等输入；完整缺项需结合缓存清单与固定来源脚本判断。主引擎依赖的 mbedTLS / curl / JPEG / Steam Audio 也未全部完成并归档。
- Android Panorama 已改用 V8 默认 ArrayBuffer allocator，移除 `v8_typeinfo_stub`；相关 uiengine.o 编译通过，完整链接和运行待验证。
- V8 4 KiB 对齐阻止最终 16 KiB 验包；应重建匹配版本库并验证 ABI。
- 本轮 `make -k` 曾因未安装 FreeType 失败；安装后 VGUI 目标单独重试通过。完整构建随后为整理工作暂停，需重新运行完整 engine 获取成功凭据。
- 本轮记录不包含 Android 设备启动、地图、输入、音频或渲染验收。

## 缓存维护

依赖任务全部退出后运行：

```bash
python3 scripts/android-dependency-cache.py export
python3 scripts/android-dependency-cache.py verify
```

导出只收录完成的 `.tar.gz`，校验固定来源哈希，忽略 `.download`。每份快照记录目标路径、字节数和 SHA-256。已完成 Git 输入包含 `.git`，用于恢复固定提交、子模块及补丁状态。不要在下载或安装期间导出。

源码下载器 `scripts/fetch-ohos-dependency-sources.py` 同时服务 Android 和 OHOS，支持 `--only`。依赖快照不要放进 `src/` 或复制到多个文档目录；补丁放 `android/patches/`，来源与版本在清单中维护。

## GitHub Actions 手动构建

工作流 `.github/workflows/android.yml` 仅由 `workflow_dispatch` 触发。在 GitHub Actions 中选择 **Android debug and release → Run workflow**，会分别运行 debug / release，互不因对方失败而取消。

CI 使用 Ubuntu 24.04 x86_64、官方 NDK r28c，恢复仓库依赖后重建宿主 protoc 2.5.0，执行脚本检查、触控/HUD 的 ASan/UBSan 宿主测试及 Android ARM64 测试交叉编译，再运行完整 `build`（含 APK 验证）。runner 没有 ARM64 Android 设备，Android 可执行文件仅交叉编译，设备测试需本地执行。

成功时上传各配置的 APK，失败时也尝试上传诊断日志和测试程序。所有 Actions artifacts 设置 `retention-days: 1`，由 GitHub 在保留期到期后清理。源码仓库中的依赖快照不受 artifact 保留期影响。首次远端运行曾因 protobuf configure 的 Termux 绝对解释器路径失败；现已修正源码并用显式 Bash 配置宿主 protoc，配置/编译日志也随诊断上传。后续 CI 已通过 protoc 和移动端宿主测试，依次暴露 DXVK 缺 glslangValidator、GLib 缺 Python packaging；workflow 已补 glslang-tools、packaging 和 Fontconfig 所需的宿主 gperf。客户端所需 bzip2_client.a 已接入 engine-deps，使用仓库源码和 NDK 构建。当前已知完整构建阻塞仍会使 CI 如实失败。

## 验证与设备

```bash
bash CSGO-Source-Linux-20260928/scripts/build-android.sh verify
bash CSGO-Source-Linux-20260928/scripts/build-android.sh install
bash CSGO-Source-Linux-20260928/scripts/build-android.sh run
```

安装要求可用的 adb 连接；多设备时设置 `ANDROID_SERIAL`。游戏资源另行同步到 `/storage/emulated/0/Games/CSGO`，缓存不包含游戏数据。验收必须同时检查构建凭据、依赖闭包、Android ABI、SONAME、16 KiB ELF / ZIP 对齐和签名；仅有入口库不能证明游戏运行成功。
