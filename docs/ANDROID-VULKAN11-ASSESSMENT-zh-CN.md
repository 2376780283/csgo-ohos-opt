# Android Mali-G57 / Vulkan 1.1 兼容性评估

评估对象：游戏目录 `/storage/emulated/0/Games/CSGO`，设备日志目录 `logs/`；本地参考仓库 `../source-engine/` 和 `../dxvk-native-port/`。评估后已开始实施：固定旧分支，在独立目录构建，使用仓库内 SDL3 适配补丁；构建与设备验证状态见 Android 构建 guide。

## 当前失败证据

设备 `logs/stdio.log` 和 `logs/app_process64_d3d9.log` 均记录：

```text
DXVK-GPLALL: 2.6.8
Skipping Vulkan 1.1 adapter: Mali-G57 MC2
A Vulkan 1.3 capable driver is required.
InitAdapterInfo adapters=0
```

这是渲染后端与驱动能力不匹配。日志中的 `Created D3D9 device successfully` 不能证明已有可用 GPU 设备；随后枚举适配器为零。

当前 `scripts/build-android.sh` 固定 Digger1955/dxvk-gplall 提交 `6a0ea561f9add008899680e6c313aa21c151e03e`，使用 SDL3。该版本设备创建实际启用 Vulkan 1.3 的 synchronization2、dynamicRendering 等功能；删除版本筛选不能补齐实现。

## 参考分支为何兼容 Vulkan 1.1

`../dxvk-native-port/` HEAD 为 `83ff83a44173f66a04bda801c2839f8ac1764d64`，remote 是 Star1xr/dxvk-native-android，Meson 版本标为 v1.9.2。不能仅根据 source-engine 的 nillerusr 来源将这个具体 DXVK 分支归为 nillerusr 本人实现。

直接代码证据：

- `src/dxvk/dxvk_instance.cpp:136` 请求 Vulkan 1.1。
- `src/d3d9/d3d9_device.cpp` 的 `GetDeviceFeatures()` 按设备支持情况启用 geometryShader、depthClamp、shaderClipDistance、textureCompressionBC 等能力，减少桌面特性的硬性要求。但仅让 feature 可选仍需对应使用路径正确处理缺失能力。
- `src/d3d9/d3d9_format.cpp` 检测 BC1/2/3 支持；缺少时映射到转换格式。
- `src/d3d9/d3d9_format_helpers.cpp` 和 `src/d3d9/shaders/d3d9_convert_dxt*` 提供 GPU DXT1/3/5 解码到 RGBA8 的实现。device.cpp 中“CPU decompression”的注释与实际 GPU shader 路径不一致，以实现为准。
- `src/dxvk/dxvk_extensions.h` 仍有必需扩展，例如 VK_KHR_image_format_list、VK_KHR_swapchain；Vulkan 1.1 版本号本身不保证所有设备都满足它。

DXT 转 RGBA8 会增大纹理内存占用：同分辨率、同 mip 层数时，相比 BC1 约 8 倍、BC2/3 约 4 倍，另有转换开销。这是资源成本，不是所有场景必然达到该倍数的总显存增长。

## source-engine 提交和补丁

`fcc78e94e32907921e14b07795e87b553facf705` 增加可选 Android DXVK 后端，包括窗口选择、D3D9 桥接、材质系统、VSync 与构建集成。`docs/android-dxvk.md` 指向 hl2box 的 `845f014a` 与 `c1388166`；本次未独立核验这两个外部提交。

`tools/dxvk/` 的三个补丁：

| 补丁 | 作用 | 对 Mali-G57 的意义 |
|---|---|---|
| reuse-partial-clear-framebuffers | 在命令记录期间复用部分清除用 framebuffer | 可评估复用，属于资源/性能处理 |
| limit-adreno-partial-clear-submissions | Qualcomm 专有驱动每 128 次部分清除触发提交 | 有明确厂商判断，不是 Mali 修复 |
| recreate-android-surface-on-resume | 前后台及恢复事件后重建 Vulkan presenter | Android 生命周期处理，移植时须适配 SDL3 |

上述补丁不负责把 DXVK 2.x 降为 Vulkan 1.1。相邻 DXVK 工作树已有六个文件的未提交修改，本次未覆盖，也未把这些修改当成干净上游提交。

参考工程文档明确说明完整游戏画面、后台恢复与 VSync 仍需设备验证；用户提供的良好运行经验有参考价值，但不能直接推导 CSGO Panorama、所有材质和地图均兼容。

## 建议方案

推荐基于固定的旧 DXVK Android 分支提供 Vulkan 1.1 后端，将其 WSI 移植到当前 SDL3，并保留移动 feature 检测及 GPU DXT 转换。SDL2 的 SDL_Window 指针不能交给 SDL3；直接用旧库替换当前 libdxvk_d3d9.so 不可作为可靠方案。

实现范围：

1. 在独立构建目录固定 DXVK 版本与补丁，保留现有工作树；使用 NDK r28c、API30、6 路构建、16 KiB ELF 对齐。
2. 适配旧 WSI 的显示器、显示模式、窗口与 Vulkan surface 接口到 SDL3，保证引擎和 DXVK 共用同一个 SDL3 实例。
3. 核对当前 CSGO 使用的 D3D9 ABI、头文件和扩展接口，不能仅凭同名导出推断二进制兼容；必要时重编 shader API。
4. 验证设备必需扩展、纹理格式与 fallback；清晰报告不支持项，避免适配器为零后继续启动。
5. 完成依赖闭包、签名、ZIP/ELF 对齐检查，再按菜单/Panorama、地图、HDR/水面/阴影、触控 HUD、VSync、前后台恢复逐项验证。比较纹理内存与帧时间。

可先用单一兼容后端完成 Mali-G57 验证；双后端自动选择需要在首次加载前决定，并隔离相同的 D3D9 导出和符号，不宜作为首轮适配的必要条件。

结论：旧分支适配具有明确代码依据，值得实施。Vulkan 1.1 已不是该分支的版本门槛，但 CSGO 的完整兼容性、内存和性能仍需实际构建及设备验证；游戏运行通过结果仍需设备验证，不能以编译或验包替代。
