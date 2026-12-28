# StarringFX

**A GPU-accelerated "star ring" particle effect for HarmonyOS — with text & QR formation. Native C++ (EGL / OpenGL ES 3) rendering through XComponent: up to 12288 ring particles + 192 dust, all computed analytically in the vertex shader at 60 fps. The swarm can gather into any text you type, or into a **scannable QR code**.**

一个适用于 HarmonyOS 的 GPU「星环」粒子特效库——支持**聚字与聚二维码**。通过 XComponent 使用原生 C++（EGL / OpenGL ES 3）渲染：最高 12288 个环粒子 + 192 个尘埃全部由顶点着色器解析计算，稳定 60 fps。粒子群可聚成任意文字，也能聚成**手机可扫的二维码**。

[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)
[![HarmonyOS NEXT](https://img.shields.io/badge/HarmonyOS-NEXT%20API%2022%2B-0a59f7)](https://developer.huawei.com/consumer/cn/harmonyos/)
[![Demo HAP](https://img.shields.io/badge/demo-HAP%20download-2ea043)](https://github.com/geerf/StarringFX/releases/tag/v1.0.0-demo)

---

## Preview / 效果预览

<!-- TODO: replace with a real screenshot or GIF
![StarringFX preview](docs/preview.gif)
-->

The ring slowly rotates and breathes; particles twinkle, drift with jitter, and periodically "eject" small groups that fade out and refill. An entrance burst animates the ring from a bright center point on surface creation. Type any text and the swarm gathers into it; type a URL and it forms a QR code that a phone can actually scan; tap "散开回环" to release everything back into the ring.

星环缓慢自转并整体呼吸；粒子闪烁、抖动漂移，并周期性向外「喷射」小股粒子后渐隐回填。surface 创建时粒子从中心亮点迸发入场。输入任意文字，粒子群会聚拢成字；输入网址则聚成手机可直接扫描的二维码；点击「散开回环」全部释放回星环。

## Features / 特性

- **Fully GPU-driven**: every particle's motion (rotation, jitter, twinkle, breathing, entrance burst, ejects, depth brightening) is an analytic function of time `t` computed in the vertex shader. The CPU only uploads a handful of uniforms per frame.
- **Self-driven render thread**: a dedicated thread paced to 60 fps, the UI thread never participates in rendering.
- **Thread-safe live parameters**: center ratio, base width, density, pause/resume are all atomics — safe to call at any time, effective on the next frame.
- **Two modes**:
  - *Fullscreen* (default): ring center at `(0.52, 0.44)` of the surface with a vignette pass.
  - *Embedded*: you specify the center ratio and a base width in vp, and the ring scales to fit (radius = `boxSide / 2 − 90` vp).
- **PC resize fallback**: on some PCs the XComponent `OnSurfaceChanged` callback never fires; `notifyStarRingSurfaceSize()` lets ArkTS push the viewport size explicitly.
- **Text formation**: rasterize any text (incl. Chinese) via `OffscreenCanvas`, sample solid pixels into a normalized point set, push it as a `Float32Array` — the ring smoothly re-targets every particle toward the glyph points while keeping twinkle/jitter alive.
- **Scannable QR formation**: generate the QR with ScanKit `generateBarcode`, sample the **light** modules (particles form the bright backplate, dark modules stay as negative-space holes), and enable QR mode — the shader freezes jitter/drift/twinkle, forces full alpha, and dust stops drawing, so the code stays stable and scannable.
- **Live look sliders**: speed / particle density / brightness / twinkle amplitude, all thread-safe atomics with smooth per-frame interpolation (no visual popping).
- **Dynamic particle budget**: an area law scales the visible particle count with the ring width (base 3840 @ 392 vp, up to 12288), with smooth target-count easing.
- Works on phone / tablet / 2-in-1.

- **全 GPU 驱动**：每个粒子的运动（自转、抖动、闪烁、呼吸、入场迸发、喷射、深度增亮）都是顶点着色器内关于时间 `t` 的解析函数，CPU 每帧只上传少量 uniform。
- **渲染线程自驱**：独立线程按 60 fps 节流渲染，UI 线程零参与。
- **线程安全实时参数**：环心比例、基准宽、密度、暂停/恢复均为原子变量，任意线程随时调用，下一帧生效。
- **两种模式**：
  - *独立全屏模式*（默认）：环心位于 surface 的 `(0.52, 0.44)`，带 vignette 暗角。
  - *应用内嵌模式*：指定环心比例与基准宽（vp），星环按比例缩放（半径 = `盒宽 / 2 − 90` vp）。
- **PC 端拉伸兜底**：部分 PC 上 XComponent 的 `OnSurfaceChanged` 回调不触发；提供 `notifyStarRingSurfaceSize()` 由 ArkTS 侧主动推送视口尺寸。
- **粒子聚字**：任意文字（含中文）经 `OffscreenCanvas` 栅格化后采样实心像素生成归一化点集，以 `Float32Array` 下发——环粒子平滑重定向到字形点，闪烁/抖动依旧保留。
- **二维码聚形（可扫）**：ScanKit `generateBarcode` 生成二维码后采样**亮区**模块（粒子聚成亮背板、黑模块为负空间留白），开启 QR 态——shader 冻结抖动/漂浮/闪烁、alpha 恒满、尘埃停绘，码面稳定可扫。
- **观感实时滑杆**：转速 / 粒子密集度 / 亮度 / 闪烁幅度，全部为线程安全原子量，逐帧平滑过渡（无视觉跳变）。
- **动态粒子预算**：面积律随环宽缩放可见粒子数（基准 3840 @ 392 vp，上限 12288），目标数缓动趋近无跳变。
- 支持手机 / 平板 / 2-in-1。

## Requirements / 环境要求

- HarmonyOS NEXT (API 22+)
- DevEco Studio 5.x+ (or the `hvigor` / `devecocli` command line)
- This repository does **not** ship signing profiles or keystores. Generate your own signing config in DevEco Studio (or with `devecocli signature generate`) before running on a real device.

- HarmonyOS NEXT（API 22 及以上）
- DevEco Studio 5.x 及以上（或 `hvigor` / `devecocli` 命令行）
- 仓库**不包含**签名 Profile 或证书文件；真机运行前请在 DevEco Studio 中配置自己的自动签名（或使用 `devecocli signature generate`）。

## Quick Start / 快速开始

```bash
# command line build — requires the HarmonyOS command line tools in PATH
hvigorw assembleHap --mode module -p product=default -p module=entry@default -p buildMode=release --no-daemon
# or simply open the project in DevEco Studio and press Build / Run
```

With your own signing config the signed demo HAP is at `entry/build/default/outputs/default/entry-default-signed.hap`; without signing, use `entry-default-unsigned.hap`. The already-built demo package can be downloaded from [Releases](https://github.com/geerf/StarringFX/releases/tag/v1.0.0-demo).

The demo page (`entry/src/main/ets/pages/Index.ets`) renders the ring fullscreen and provides:

- **Text input + 聚字 / 散开回环** — gathers the swarm into the typed text (auto-demo 2.5 s after launch), releases it back to the ring
- **URL input + 聚二维码** — forms a scannable QR code (light-module sampling + QR mode); "收起面板" collapses the bottom panel so the code is fully exposed for scanning; the collapsed bar keeps 聚字 / 散开回环 / 聚二维码 one tap away
- **Four look sliders** — speed / density / brightness / twinkle with live readouts (e.g. `1.2s`, `3840粒`, `80%`)

演示页（`entry/src/main/ets/pages/Index.ets`）全屏渲染星环，提供：

- **文字输入 + 聚字 / 散开回环** —— 粒子群聚成输入文字（启动 2.5 s 后自动演示聚字），散开释放回星环
- **网址输入 + 聚二维码** —— 聚成可扫二维码（亮区采样 + QR 态）；「收起面板」折叠底部面板露出完整二维码供扫描；折叠条上聚字 / 散开回环 / 聚二维码一键可达
- **四个观感滑杆** —— 转速 / 密集度 / 亮度 / 闪烁，带实际读数（如 `1.2s`、`3840粒`、`80%`）

## API / 接口

All functions are exported from `libstarringfx.so`:

| Function | Description |
|---|---|
| `registerStarRingContext(ctx: object): boolean` | Call in `XComponent.onLoad(ctx)` to register surface lifecycle callbacks. |
| `setStarRingDensity(densityPixels: number): void` | Pass `display.getDefaultDisplaySync().densityPixels`; affects sprite sizes / jitter. |
| `setStarRingCenter(cxRatio, cyRatio, baseWidthVp): void` | Embedded mode. `baseWidthVp > 0`: ring center ratio + base width in vp; `baseWidthVp = 0`: restore fullscreen mode (default center `0.52 / 0.44`). |
| `notifyStarRingSurfaceSize(wPx, hPx): void` | Explicitly push the surface viewport size in px (PC fallback where `OnSurfaceChanged` never fires). Idempotent with the automatic callback. |
| `starRingPause(): void` | Pause rendering (render thread sleeps, surface kept). |
| `starRingResume(): void` | Resume rendering. |
| `sendStarRingPoints(points: Float32Array, count: number, boxAspect: number, qrMode?: boolean): void` | Push a formation target point set (2 floats per point, normalized to `[-0.5, 0.5]` around the bbox center); the swarm gathers into it. `qrMode: true` enables QR mode (frozen jitter/twinkle, full alpha, no dust) so the code stays scannable. |
| `clearStarRingPoints(): void` | Release the formation — particles scatter back into the ring. |
| `setStarRingSpeed(speedMul: number): void` | Rotation speed multiplier `0~3` (1 = default, ~20 s per revolution). Time is integrated CPU-side so phase stays continuous across changes. |
| `setStarRingParticleDensity(densityMul: number): void` | Particle density multiplier `0.25~3` on top of the area-law budget; the visible count eases to the new target without popping. |
| `setStarRingBrightness(brightness: number): void` | Global brightness multiplier `0.2~2.5`, applied to ring / formation / dust alpha. |
| `setStarRingTwinkle(twinkleMul: number): void` | Twinkle amplitude multiplier `0~2` (0 = no twinkle). Ignored while QR mode is active. |

所有接口由 `libstarringfx.so` 导出：

| 接口 | 说明 |
|---|---|
| `registerStarRingContext(ctx: object): boolean` | 在 `XComponent.onLoad(ctx)` 中调用，注册 surface 生命周期回调。 |
| `setStarRingDensity(densityPixels: number): void` | 传 `display.getDefaultDisplaySync().densityPixels`；影响精灵尺寸 / 抖动幅度。 |
| `setStarRingCenter(cxRatio, cyRatio, baseWidthVp): void` | 内嵌模式。`baseWidthVp > 0`：环心比例 + 基准宽（vp）；`baseWidthVp = 0`：恢复独立全屏模式（默认环心 `0.52 / 0.44`）。 |
| `notifyStarRingSurfaceSize(wPx, hPx): void` | 主动推送 surface 视口尺寸（px），用于 `OnSurfaceChanged` 不触发的 PC 端；与自动回调幂等。 |
| `starRingPause(): void` | 暂停渲染（渲染线程休眠，surface 保留）。 |
| `starRingResume(): void` | 恢复渲染。 |
| `sendStarRingPoints(points: Float32Array, count: number, boxAspect: number, qrMode?: boolean): void` | 下发聚形目标点集（每点 2 个 float，相对包围盒中心归一化到 `[-0.5, 0.5]`），粒子群聚拢成该形状。`qrMode: true` 开启二维码态（冻结抖动/闪烁、alpha 恒满、尘埃停绘）保证可扫。 |
| `clearStarRingPoints(): void` | 释放聚形——粒子散开回星环。 |
| `setStarRingSpeed(speedMul: number): void` | 转速倍率 `0~3`（1 = 默认，约 20 s 一圈）。时间在 CPU 侧积分，调整时相位连续不跳变。 |
| `setStarRingParticleDensity(densityMul: number): void` | 粒子密集度倍率 `0.25~3`（叠加在面积律预算之上）；可见粒子数缓动趋近新目标，无跳变。 |
| `setStarRingBrightness(brightness: number): void` | 亮度倍率 `0.2~2.5`，作用于星环 / 聚形 / 尘埃 alpha。 |
| `setStarRingTwinkle(twinkleMul: number): void` | 闪烁幅度倍率 `0~2`（0 = 关闭闪烁）。QR 态下自动忽略。 |

### Embedded mode geometry / 内嵌模式几何

```
baseW   = min(winW, winH * 1080 / 1920)                     // ring base width (vp)
boxSide = min(2 * (0.47 * baseW + 90), max(winW, winH))     // XComponent square size (vp)
ring radius = boxSide / 2 − 90                              // (vp, dust margin)
```

Use a square XComponent of `boxSide`, call `setStarRingCenter(0.5, 0.5, baseW)`, and the ring will fit exactly inside the box with a 90 vp dust margin.

使用边长 `boxSide` 的正方形 XComponent，调用 `setStarRingCenter(0.5, 0.5, baseW)`，星环将精确填满方盒并在四周留出 90 vp 的尘埃边距。

## Integration / 集成到你的项目

1. Copy `entry/src/main/cpp/` (`star_ring_renderer.h/.cpp` + the star-ring part of `napi_init.cpp`) into your module and merge the CMake target:

   ```cmake
   add_library(yourlib SHARED napi_init.cpp star_ring_renderer.cpp)
   target_link_libraries(yourlib PUBLIC
       libace_napi.z.so libace_ndk.z.so libhilog_ndk.z.so libEGL.so libGLESv3.so)
   ```

2. Declare the NAPI surface in a `.d.ts` next to your module (see `entry/src/main/ets/libstarringfx.so/index.d.ts`).

3. Wire up the XComponent (ArkTS):

   ```ts
   import nativeCap from 'libstarringfx.so';
   import display from '@ohos.display';

   XComponent({ id: 'starring', type: XComponentType.SURFACE, libraryname: 'starringfx' })
     .onLoad((ctx?: object) => {
       if (ctx) {
         nativeCap.registerStarRingContext(ctx);
       }
       nativeCap.setStarRingDensity(display.getDefaultDisplaySync().densityPixels);
       // embedded mode (optional):
       nativeCap.setStarRingCenter(0.5, 0.5, baseW);
     })
     .width(boxSide).height(boxSide)
   ```

4. On window resize during embedded mode, re-measure and push:

   ```ts
   nativeCap.setStarRingCenter(0.5, 0.5, newBaseW);
   nativeCap.notifyStarRingSurfaceSize(boxSide * densityPx, boxSide * densityPx);
   ```

1. 将 `entry/src/main/cpp/`（`star_ring_renderer.h/.cpp` 与 `napi_init.cpp` 中的星环桥接部分）复制进你的模块，并合并 CMake 目标：

   ```cmake
   add_library(yourlib SHARED napi_init.cpp star_ring_renderer.cpp)
   target_link_libraries(yourlib PUBLIC
       libace_napi.z.so libace_ndk.z.so libhilog_ndk.z.so libEGL.so libGLESv3.so)
   ```

2. 在模块旁声明 NAPI 接口的 `.d.ts`（参考 `entry/src/main/ets/libstarringfx.so/index.d.ts`）。

3. 接线 XComponent（ArkTS）：

   ```ts
   import nativeCap from 'libstarringfx.so';
   import display from '@ohos.display';

   XComponent({ id: 'starring', type: XComponentType.SURFACE, libraryname: 'starringfx' })
     .onLoad((ctx?: object) => {
       if (ctx) {
         nativeCap.registerStarRingContext(ctx);
       }
       nativeCap.setStarRingDensity(display.getDefaultDisplaySync().densityPixels);
       // 内嵌模式（可选）：
       nativeCap.setStarRingCenter(0.5, 0.5, baseW);
     })
     .width(boxSide).height(boxSide)
   ```

4. 内嵌模式下窗口尺寸变化时，重新测量并推送：

   ```ts
   nativeCap.setStarRingCenter(0.5, 0.5, newBaseW);
   nativeCap.notifyStarRingSurfaceSize(boxSide * densityPx, boxSide * densityPx);
   ```

## Technical Notes / 技术要点

- **Analytic particles**: each particle stores only `(theta0, omega, rho, h)` + look/jitter/twinkle attributes in static VBOs. The vertex shader reconstructs its position at time `t` — no per-frame CPU simulation, no buffer re-upload.
- **Ejects**: up to 32 concurrent "eject" slots are uploaded as uniforms (`uEjectA/uEjectB`); ejected particles interpolate toward an outward direction, fade, then refill from their orbit.
- **Rendering thread**: creates its own EGL context/surface bound to the OHNativeWindow from the XComponent callback, renders at ~60 fps, and joins on surface destroy. All cross-thread state is `std::atomic` or mutex-guarded.
- **Surface size bootstrap**: `OnSurfaceCreated` actively queries the component size (some devices never fire `OnSurfaceChanged`), so the first frame is never black.
- **Formation re-targeting**: a formation point set is stored in a CPU-side target buffer; on arrival the per-particle targets are rebuilt (`buildTextTargets`) and the vertex shader interpolates orbit-position → glyph-position, so the swarm flows into the shape instead of teleporting. Point sets are passed as typed arrays (zero-copy friendly) — e.g. text rasterized on an `OffscreenCanvas`, or a ScanKit QR bitmap sampled on its **light** modules so particles build the bright backplate and dark modules remain negative space (scanners reject inverted codes).
- **QR mode**: a shader flag (`uQR`) freezes jitter/drift/twinkle, forces full alpha and full sprite size; the CPU skips dust drawing; the panel-collapse pattern in the demo keeps the code unobstructed. All three layers are required for reliable scanning.
- **Look parameters**: rotation time is integrated CPU-side (`t += dt · speedMul`) so speed changes keep phase continuity; brightness/twinkle/density are atomics multiplied into the analytic amplitudes each frame.
- **Dynamic budget**: `calcDrawCount` scales the visible particle count by the ring area (base 3840 @ 392 vp, clamp 256~12288), and `drawN` eases toward the target (`drawNf += (target − drawNf) · min(1, dt·6)`) so density changes never pop.

- **解析式粒子**：每个粒子只在静态 VBO 中存 `(theta0, omega, rho, h)` 与外观/抖动/闪烁属性，位置由顶点着色器在时间 `t` 重建——无需逐帧 CPU 模拟，无需重传缓冲。
- **喷射**：最多 32 个并发「喷射」槽以 uniform（`uEjectA/uEjectB`）上传；被喷射粒子沿外向插值位移、渐隐，随后回到原轨道回填。
- **渲染线程**：基于 XComponent 回调传入的 OHNativeWindow 自建 EGL context/surface，按 ~60 fps 渲染，surface 销毁时收线程；所有跨线程状态为 `std::atomic` 或互斥锁保护。
- **surface 尺寸自举**：`OnSurfaceCreated` 主动查询组件尺寸（部分设备 `OnSurfaceChanged` 永不触发），保证首帧不黑屏。
- **聚形重定向**：聚形点集存于 CPU 侧目标缓冲；点集到达时逐粒子重建目标（`buildTextTargets`），顶点着色器在轨道位置与字形位置间插值，粒子「流动」成形状而非瞬移。点集以 typed array 下发（零拷贝友好）——文字用 `OffscreenCanvas` 栅格化，二维码采样 ScanKit 位图的**亮区**模块（粒子构成亮背板、黑模块留负空间；扫码器不认反色码）。
- **QR 态**：shader 标志位（`uQR`）冻结抖动/漂浮/闪烁、强制满 alpha 与满精灵尺寸；CPU 侧停绘尘埃；demo 的折叠面板保证码面无遮挡。三层齐备才能稳定可扫。
- **观感参数**：旋转时间在 CPU 侧积分（`t += dt · speedMul`），调速相位连续；亮度/闪烁/密度为原子量，逐帧乘进解析幅度。
- **动态预算**：`calcDrawCount` 按环面积缩放可见粒子数（基准 3840 @ 392 vp，夹取 256~12288），`drawN` 向目标缓动（`drawNf += (target − drawNf) · min(1, dt·6)`），密度变化不跳变。

## Project Structure / 项目结构

```
entry/src/main/
├── cpp/
│   ├── CMakeLists.txt          # builds libstarringfx.so
│   ├── napi_init.cpp           # NAPI bridge: XComponent callbacks + exported functions
│   ├── star_ring_renderer.h    # renderer interface
│   └── star_ring_renderer.cpp  # EGL/GLES3 particle renderer (vertex-shader driven)
├── ets/
│   ├── libstarringfx.so/index.d.ts   # NAPI type declarations
│   └── pages/Index.ets         # demo page
└── module.json5
```

## License

MIT © 2026 HuabanTech. See [LICENSE](LICENSE).
