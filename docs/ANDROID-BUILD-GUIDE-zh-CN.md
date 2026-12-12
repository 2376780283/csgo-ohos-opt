# Android ARM64 构建 guide

## 验证范围

本轮环境为 Termux ARM64、NDK r28c、API 30、SDK platform 36 / Build Tools 36.1.0。完整引擎 26 个模块已构建，V8 6.6.346 已从源码重建为 16 KiB LOAD 对齐；此前 APK 的 50 库依赖、签名与对齐检查通过。设备运行已进入引擎，但原 DXVK-GPLALL 2.6.8 排除了 Vulkan 1.1 的 Mali-G57 MC2。兼容后端已用 6 路编译完成，新 release APK 已通过 50 库依赖、签名、ZIP/ELF 16 KiB 对齐检查；菜单和地图运行尚未验收。

DXVK 改用 Star1xr/dxvk-native-android 的固定提交 `83ff83a44173f66a04bda801c2839f8ac1764d64`（1.9.2 基线），通过 `android/dxvk-vulkan11-sdl3.patch` 适配 SDL3，包含移动功能检测、DXT GPU 转换及 Android 恢复处理。源码与构建分别隔离到 `deps/dxvk-vulkan11`、`dxvk-vulkan11-build`；APK 声明 Vulkan 1.1。旧缓存中的 DXVK 安装快照不能替代运行 `deps` 重建新后端。

## 工具与环境

安装 bash、Python 3.12+、Clang、make、CMake、Ninja、Meson、pkg-config、Git、curl、rsync、Perl、Java，以及 SDK / NDK。Termux 宿主 VPC 另需 `libiconv` 和 `libandroid-glob`。NDK 必须包含可在当前宿主运行的工具：Termux ARM64 使用 `linux-arm64/bin`，GitHub Ubuntu 使用官方 `linux-x86_64/bin`。脚本按宿主自动选择，也可设置 `ANDROID_NDK_HOST_TAG`。

```bash
export ANDROID_NDK_ROOT="$HOME/toolchains/ndk/android-ndk-r28c"
export ANDROID_SDK_ROOT="$HOME/toolchains/android/android-sdk"
export BUILD_CONFIG=release
export BUILD_JOBS=6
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

统一入口为 `bash CSGO-Source-Linux-20260928/scripts/build-android.sh build`，顺序为 deps → text-deps → engine → native → package → verify。构建成功与设备地图运行验收分别记录。

产物：`CSGO-Source-Linux-20260928/runtime/android/<配置>/csgo-android-<配置>.apk`。release 当前也使用本地开发签名，不能直接视为发布包。配置切换使用 `BUILD_CONFIG=debug|release`；禁止混用不同配置的构建凭据。

## 当前未完成项

- 缓存不包含尚未下载完成的 OpenSSL、Cairo、GVDB、proxy-libintl 等输入；完整缺项需结合缓存清单与固定来源脚本判断。主引擎依赖的 mbedTLS / curl / JPEG / Steam Audio 也未全部完成并归档。
- Android Panorama 已改用 V8 默认 ArrayBuffer allocator，移除 `v8_typeinfo_stub`；完整链接通过，画面待设备验证。
- V8 的旧 GN / NDK 兼容构建目前仍需进一步固化为可复现流程，不能依靠本机临时构建树完成全新离线重建。
- Vulkan 1.1 后端需要设备确认扩展、菜单、地图、纹理内存、前后台恢复和性能；当前没有完整游戏运行通过记录。

## Panorama 资源包兼容

若启动报 `Resource panorama/code.pbin has invalid data`，ZIP CRC 正确并不代表 RSA 签名有效。本地导入包曾无法通过源码内公钥验证；不要关闭签名校验。Android release 现已显式编译资源、配置与按键绑定的散装加载路径，在不存在 `code.pbin` 时使用散装文件。旧构建 `9db683bb2367bfcec5b6` 不包含此修复（`DEVELOPMENT_ONLY=1` 只在 debug 段），必须更新 APK。可对可信本地资源执行：

```bash
python3 CSGO-Source-Linux-20260928/scripts/prepare-android-panorama.py \
  /storage/emulated/0/Games/CSGO/csgo/panorama/code.pbin.depot \
  /storage/emulated/0/Games/CSGO/csgo
```

脚本先验证容器、路径及 ZIP CRC，完整展开后将 `code.pbin` 移至 `csgo/code.pbin.before-loose-import`，原有同名散装文件备份到 `csgo/panorama-before-loose-import`。备份放在 Panorama 搜索树外，避免误加载。源 `.depot` 保留；重复导入会拒绝覆盖备份。它不验证资源来源，也不保证新版零售 XML 类型与当前引擎兼容，菜单和地图仍需设备验证。资源展开与 Android release 加载修复必须同时具备；旧 APK 需要更新。

若报 `Unable to find child 'HudTopLeft'`，先查看 `logs/stdio.log` 前面的布局解析错误。已确认导入包的 `hud.xml` 包含当前源码没有注册的 `CCSGOTabletPanoLayer`、`CSGORadialRadio`，会使整个 HUD 解析中止。导入脚本会将已审查确认源码缺失的 `CCSGOTabletPanoLayer`、`CSGORadialRadio`、`CSGOHudPassiveItems`、`CCSGORadialMenuBase`、`ControlLibTestPanel` 类型改为普通 `Panel` 并保留所有 ID 和子节点，覆盖整个 layout 目录。这些组件的专有功能尚未实现，不等于完整 HUD 功能通过。对已展开目录可单独执行：

```bash
python3 CSGO-Source-Linux-20260928/scripts/prepare-android-panorama.py \
  --repair-hud-only \
  /storage/emulated/0/Games/CSGO/csgo/panorama/code.pbin.depot \
  /storage/emulated/0/Games/CSGO/csgo
```

修改前布局备份在 `csgo/panorama-layout-before-compat/`（早期单文件修复另存 `csgo/panorama-hud-before-compat.xml`），无需重装 APK。静态审查已检查 219 个布局、989 处资源引用及客户端源码直接引用的布局；剩余缺失引用是 `layout/popups/popup_settings.xml`、`styles/playerprofile.css`、`layout/playerprofile.xml`，不能以空文件代替。运行日志另有 `LobbyAPI is not defined`，菜单脚本兼容仍待处理。

设备已报告构建 `0f830a4c4b972e08500e` 进入菜单。当前移动模式由 `gameui_interface.cpp` 明确加载 `mobile/base.xml`，呈现本地对战菜单；它不是完整零售主菜单。零售 `mainmenu.xml` 存在，但脚本依赖当前源码未提供的 `MyPersonaAPI`、`LobbyAPI` 等接口，直接切回无法正常初始化。资源更新构建 `e011e348a1ee97c1c76c` 增加接入现有操作的左侧导航，并在移动样式中定义原先缺少的主题变量；仍需设备验证。本地对战、设置及触屏功能沿用已有实现，库存、好友、在线匹配和零售菜单初始化尚未恢复。APK 签名、依赖及 16 KiB 验证通过不代表这些功能运行通过。

原版菜单切换构建 `1159cd17ed8ef87ae4f0`：移动模式也加载 `layout/base_mainmenu.xml`，触屏组件改为独立窗口，Home 状态隐藏移动菜单。`scripts/prepare-android-panorama.py --retail-fallback-only SOURCE GAME` 可为现有 loose 布局安装离线 JS fallback（当前共享资源已执行）；模板在 `android/app/src/main/assets/mobile_ui/retail_fallback.js`，生成到 `panorama/scripts/android_retail_fallback.js`。扫描得到 32 个 API 名称，219 个布局在执行原脚本前引入 fallback，仅补缺失全局对象，保留原生绑定。会话返回离线结构，GC/库存有效性返回 false，未实现调用输出一次 `OFFLINE_TODO`；未知方法采用临时类型推断返回值，仍可能与零售脚本的具体契约不匹配，需要设备日志逐项收紧。设置 fallback 目前仅存在于 JS 内存，未连接引擎 cvar；在线匹配、库存、好友等仍未实现。原布局备份在 `csgo/panorama-before-retail-fallback/`。Node 已验证语法、保留原生绑定及关键返回值；引擎和 APK 检查通过，原版菜单真机初始化尚待验证。此前三个缺失布局/样式目标仍待补齐。

构建 `1159cd17ed8ef87ae4f0` 的设备日志确认 `mainmenu.xml` 在 `CSGOChat` 解析失败：虽然源码声明了工厂，Android 客户端生成 Makefile 未包含 `csgo_chat.cpp`，因此源码注册扫描不能代表实际包内类型。资源准备脚本现将该离线聊天节点替换为 `Panel`，保留 `PartyChat` ID 和其余原版布局；原文件备份为 `csgo/panorama-mainmenu-before-chat-fallback.xml`。同一日志中的大厅事件注册失败另由 fallback 处理：原生注册成功时保持原行为，仅针对缺失事件返回本地句柄，支持当前上下文内派发及注销；不会产生真实在线服务事件。已在共享资源应用，继续使用此 APK 即可，无需重装。Node 验证了原生事件保留、本地事件注册/派发/注销，布局逐字节核对仅改变聊天类型；原版菜单下一次设备启动仍待验收。

随后黑屏日志定位到 `promoted_settings.js:77`：已有原生 `GameInterfaceAPI.GetSettingString` 对缺失 cvar 返回 `undefined`，导致 `.split(':')` 异常并中断 `mainmenu.js` 初始化，容器停留在默认 `opacity:0`。兼容层现仅将三个设置读取方法的 null/undefined 结果归一化为空字符串或 0，保留非空原生返回值；共享资源已更新，无需重装 APK。Node 模拟缺失设置，执行原版 promoted-settings、licenseutil、mainmenu 脚本及 CSGOShowMainMenu 回调，确认导出和显示类生效；真机显示仍待验证。此时日志约 59 FPS 是黑屏期间数据，不能作为正常菜单或地图性能验收。

菜单显示后文字不可见：设备日志显示 31 个字体注册成功，但绘制出现 `skipping run with no font`。Pango 初始化预热先于自定义字体注册，可能缓存空字体集合；Android 字体集合注册后现调用 `pango_fc_font_map_config_changed` 和 `pango_context_changed`，使后续布局重新选择字体。该修复需要新 APK；编译及验包不代表真机文字显示已通过。

开始游戏页面空白的设备日志另定位到 `GameTypesAPI.GetConfig` 未实现，以及大厅设置缺少 `options.server`。资源准备脚本现扫描游戏根下 `maps/*.bsp`，为原版页面生成单地图组和离线模式配置；Lobby fallback 补齐本地房主、设置合并、更新事件，并将开始按钮接到经本地地图白名单校验的 `game_type` / `game_mode` / `map` 命令。当前资源扫描到 33 个 BSP、25 个经典模式地图组。Node 验证原版开始游戏脚本初始化、配置和设置契约、开图命令及无效地图拒绝；真机地图列表、点击开图和地图运行仍待验收。运行 `--retail-fallback-only` 可在新增地图后刷新列表；本次修改共享脚本即可生效，无需重建 APK。

用户报告约 5～6 FPS，具体场景尚未确认。性能基线构建 `5b105f7d866fab276631` 将 HostState 的逐帧日志改为每 5 秒输出一次 `CSGO_PERF` 平均 FPS/毫秒，移除旧 DXVK 不支持的 `dxvk.enableAsync` 配置，改用该后端支持的两个 state-cache 编译线程。共享目录 `csgo/cmdline.txt` 已设置 `render=960x432|-mat_antialias|0|-mat_aaquality|0|+mat_vsync|0|+fps_max|60|+cl_showfps|1`；删除此文件即可撤销这组启动参数。实际交换链尺寸以日志为准。已存的 75% 3D 渲染比例仍会应用；HUD/UI 使用交换链分辨率。Mali 缺少 BC 支持，当前 DXT 解码为 RGBA8 的纹理内存/带宽开销仍待测量。此构建已完成引擎及 APK 验证，但优化后帧率尚未实测；比较社区版本时必须对齐设备、地图、机器人数量、分辨率及画质。不要将已实现的 HUD 面板统一替换为普通 Panel，否则可能造成类型转换错误。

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

## 本地离线账户

沿用原版玩家卡右侧“编辑社区资料”操作，不新增侧栏或通用玩家卡按钮。本地 ID 与 Steam 身份隔离，不代表 Steam/GC 登录、好友或在线库存。

- 昵称受引擎 userinfo 缓冲区限制：1～63 个 UTF-8 字节，例如最多 21 个常见汉字；拒绝非法 UTF-8、控制字符、`=` 和全 ASCII 空格。不是“63 个 Unicode 字符”。保存与加载共用原生校验，弹窗按相同字节规则预检。
- 配置读取丢弃超长整行；ID 只接受 `local-` 加 16 位小写十六进制，旧固定默认 ID/无效 ID 走迁移；头像仅接受安全的 PNG/VTF 文件名。缺失图片回退仍需设备验收。
- 回归：`node CSGO-Source-Linux-20260928/scripts/test-offline-profile.js`（需支持 C++17 的 clang++，执行真实 JS 保存入口、原生校验及提取的原生 Load/Save/SaveProfile 方法），以及 `node CSGO-Source-Linux-20260928/scripts/test-offline-session.js`。文件回归覆盖首次创建多级目录、昵称/头像/ID 重载、临时路径不可写时旧文件保留及内存回滚、无效 ID 迁移、危险头像和超长行拒绝、目录删除后重新保存；引擎与文件系统目录服务使用宿主替身，不代表设备端到端验收。
- 账户保存会创建目标目录；原版“编辑社区资料”的可见性判断同时接受本地账户 ID，避免 Steam 自身判断隐藏本地入口。JS 回归已覆盖本地卡、Steam 自身及其他玩家卡的入口判断。
- 原生 `OfflineProfileAPI.GetLicenseType()` 在 `CSGO_OFFLINE_PROFILE_DIR` 非空时返回 UI 兼容状态 `purchased`，否则返回空字符串；缺失原生 MyPersona 时由兼容脚本转发。此状态不提供 Steam/GC 服务。回归执行原版 `LicenseUtil`，覆盖离线状态通过、空状态仍受限制、旧 APK 缺少方法时安全回退、已有 MyPersona 保留。
- 最新 release engine/native 构建通过，APK：`CSGO-Source-Linux-20260928/runtime/android/release/csgo-android-release.apk`；SHA-256：`24cabf06ba266e8eb9650ce1e8794d25f29139e660e03b69305755a4bb909b74`。APK 签名、对齐和原生依赖检查通过；这不代表真机账户流程验收通过。
- 外部 Panorama 已另行同步；安装 APK 后还必须完整退出并重启游戏。设备待验收：原按钮可见/点击、弹窗关闭上下文后存活、PNG/VTF 显示、取消/保存/重启、离线地图昵称头像一致性。宿主文件回归通过；设备写入失败、权限变化及真实进程重启恢复仍待验收。

## 地图内 Panorama 触控

修复 `9e57244b` 的三处问题：触摸模式不再仅依据 `IsInGame()`，而结合 GameUI 状态及 Panorama 鼠标捕获标志，在选队/购买/暂停等菜单期间切 UI，隐藏触控 HUD 并清空移动/攻击状态；每帧对输入源幂等同步，避免暂停返回后停在 DISABLED。touch 布局使用无 ID 根节点和真实 `TouchControls` 子节点，加载失败会警告并禁用游戏热区；脚本仅在 touch 布局中运行，安装器移除旧外层重复 include。摇杆在每批触点事件后更新，包含按下、移动、释放和重置。

回归命令：`python3 CSGO-Source-Linux-20260928/scripts/test-panorama-touch.py`。覆盖真实原生方法体的菜单模式切换、外部 DISABLED 恢复、摇杆更新/释放、多指移动加开火和切菜单清理；检查布局根节点、真实 JS 的七个控件创建，以及安装器升级/重复执行稳定性。宿主测试和 release engine/native 构建通过，外部 Panorama 已同步；不代表设备验收已完成。

触控 review 后，Label 改为内容高度并在按钮内水平/垂直居中；ESC 不再只执行绑定的 cancelselect，而明确调用 gameui_activate 打开游戏暂停 UI。新增独立 LMB/RMB（主攻击/副攻击，不是菜单鼠标事件注入），可编辑位置；与 FIRE/ALT 共用按住计数，松开一个别名不会中断另一个仍按住的按钮。编辑工具在视觉层级和命中顺序上优先，避免被拖动后的游戏按钮遮挡。回归覆盖 ESC 命令、左右键共享释放和工具重叠命中；实机文字居中、ESC 暂停和副攻击效果仍待验收。

新增 ESC、CTRL、B、C、Q、U、TAB、T、L、M：B 沿用原购买按钮；CTRL 按住蹲下；其他键（除 ESC）读取当前键位绑定。无绑定时分别回退到 cancelselect、buymenu、radio3、lastinv、messagemode2、+showscores、+spray_menu、teammenu；L 无原版默认动作，未绑定时不执行命令。Tab/T 及其他 `+` 绑定保存对应释放命令，松手/取消/重置时释放；菜单切换先停止移动、攻击和蹲下。U 仅触发队伍聊天入口，不代表手机软键盘或在线聊天已验收。

设备日志确认过一次“按钮不可见但原生热区可操作”：`touch_controls.js` 调用未导出的 `GameInterfaceAPI.GetSettingInt`，在首次布局尺寸设置前抛异常。已改为 `Number(GetSettingString(...))`，并在 JS 回归中移除虚构的 GetSettingInt mock，覆盖首次尺寸/位置、编辑状态切换及拖动位置刷新。修正脚本已同步外部 Panorama；此修正不改原生库，无需因它重新安装 APK，但必须完整重启游戏。实机恢复显示仍需验收。

另增数字 `1～8` 触摸键，优先使用当前数字键绑定，未绑定时执行 `slot1～slot8`。数字键支持位置编辑；其配置追加在旧布局后，不改变旧按键位置索引。新增按键、命中范围和默认槽位命令已通过宿主回归，实际换武器/道具仍待设备验收。

触控编辑遵循 `../source-engine/game/client/touch.cpp` 的 EditEvent 交互：在编辑模式中点按选中控件，第一指拖动位置，第二指在屏幕任意位置拖动以改宽高；松手后按 50 列网格和当前屏幕宽高比吸附。坐标与尺寸分别由归档设置 `cl_touch_layout`、`cl_touch_sizes` 保存，显示矩形和原生命中区域读取同一组值。`CANCEL` 和离开游戏模式会恢复进入编辑前的坐标、尺寸；`RESET` 清除坐标及尺寸配置回到默认；`SAVE` 通过 `host_writeconfig` 持久化。最小尺寸为两格。宿主回归覆盖单指移动、双指缩放、吸附、尺寸持久化、默认尺寸回退和命中区域。

触控编辑遵循 `../source-engine/game/client/touch.cpp` 的 EditEvent 交互：在编辑模式中点按选中控件，第一指拖动位置，第二指在屏幕任意位置拖动以改宽高；松手后按 50 列网格和当前屏幕宽高比吸附。坐标与尺寸分别由归档设置 `cl_touch_layout`、`cl_touch_sizes` 保存，显示矩形和原生命中区域读取同一组值。`CANCEL` 和离开游戏模式会恢复进入编辑前的坐标、尺寸；`RESET` 清除坐标及尺寸配置回到默认；`SAVE` 通过 `host_writeconfig` 持久化。重置标志确保 JS 在空设置时立刻重绘默认值；最小尺寸为两格。宿主回归覆盖单指移动、双指缩放、吸附、尺寸持久化、默认尺寸/位置恢复和命中区域。

右上角 `EDIT` 进入布局编辑模式，拖动各游戏按键或摇杆；编辑期间不产生游戏动作。`SAVE` 通过归档 cvar `cl_touch_layout` 与 `host_writeconfig` 保存；`RESET` 恢复默认布局，仍需 SAVE 确认；`CANCEL` 或切离游戏模式放弃本轮编辑。位置使用归一化坐标并限制在屏幕内，视觉与原生命中区域共同读取此配置。编辑工具本身固定在顶部以免拖丢。编辑位置、保存后重启及不同分辨率的实机效果待验收。

设备必须安装新版 APK 并完整退出重启，依次验证选队点击、全部触控区域显示、移动/拖视角/开火并行、购买菜单点击及关闭、暂停菜单点击及返回。确认触摸 UI 不会让角色移动或开火，松开摇杆立即停止；检查新日志中不再出现 `touch_controls.xml` 解析错误。

## 验证与设备

```bash
bash CSGO-Source-Linux-20260928/scripts/build-android.sh verify
bash CSGO-Source-Linux-20260928/scripts/build-android.sh install
bash CSGO-Source-Linux-20260928/scripts/build-android.sh run
```

安装要求可用的 adb 连接；多设备时设置 `ANDROID_SERIAL`。游戏资源另行同步到 `/storage/emulated/0/Games/CSGO`，缓存不包含游戏数据。验收必须同时检查构建凭据、依赖闭包、Android ABI、SONAME、16 KiB ELF / ZIP 对齐和签名；仅有入口库不能证明游戏运行成功。
