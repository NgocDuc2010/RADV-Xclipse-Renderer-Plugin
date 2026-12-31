<div align="center">

# RADV-Xclipse Renderer Plugin

**Open-source Mesa 3D RADV + AMD FidelityFX™ FSR 1.0 renderer plugin for *Minecraft: Java Edition* on Samsung Exynos Xclipse GPUs**

[![Version](https://img.shields.io/badge/Version-v2.0.0-2e7d32?style=flat-square)](https://github.com/NgocDuc2010/RADV-Xclipse-Renderer-Plugin/releases)
[![Vulkan](https://img.shields.io/badge/Vulkan-1.4.370%20(RADV)-c62828?style=flat-square)](#overview--rendering-architecture)
[![License](https://img.shields.io/badge/License-Apache--2.0-blue?style=flat-square)](LICENSE)
[![ABI](https://img.shields.io/badge/ABI-arm64--v8a%20%E2%80%A2%2016%20KB%20Ready-5c6bc0?style=flat-square)](#build-from-source)
[![Android](https://img.shields.io/badge/Android-8.0%2B%20(API%2026%2B)-3ddc84?style=flat-square&logo=android&logoColor=white)](#installation--usage)
[![GPUs](https://img.shields.io/badge/GPUs-Samsung%20Xclipse%20530%E2%80%93960-1428a0?style=flat-square)](#supported-gpus--default-tuning)
[![Launchers](https://img.shields.io/badge/Launchers-FCL%20%7C%20ZL%20%7C%20ZL2-ff7043?style=flat-square)](#compatible-launchers)

*Built for **Fold Craft Launcher (FCL)**, **Zalith Launcher (ZL)**, and **Zalith Launcher 2 (ZL2)** — powered by [`JimVulkan/radv-xclipse`](https://github.com/JimVulkan/radv-xclipse) (`v2.0.0`), Mesa Zink, and [`RendererPlugin-v2`](https://github.com/ZalithLauncher/RendererPlugin-v2).*

</div>

> **Disclaimer**: This is an independent, open-source community project and is not affiliated with, sponsored by, or endorsed by Samsung Electronics, AMD, Mojang Studios, Microsoft, Mesa 3D, or any launcher maintainers. Also this is a project made with AI, so I will not guarantee stability.

---

## Table of Contents

- [Overview & Rendering Architecture](#overview--rendering-architecture)
- [Supported GPUs & Default Tuning](#supported-gpus--default-tuning)
- [Key Features](#key-features)
- [Real-Device Verification](#real-device-verification)
- [Installation & Usage](#installation--usage)
- [Configuration Reference (`radv_fsr.cfg`)](#configuration-reference-radv_fsrcfg)
- [Build From Source](#build-from-source)
- [Project Structure](#project-structure)
- [Troubleshooting & FAQ](#troubleshooting--faq)
- [Acknowledgements](#acknowledgements)
- [License](#license)

---

## Overview & Rendering Architecture

**RADV-Xclipse Renderer Plugin** packages the open-source Mesa 3D **RADV** Vulkan driver tailored for Samsung Exynos **Xclipse** GPUs together with a non-invasive, in-process **AMD FidelityFX™ Super Resolution 1.0 (FSR 1.0)** Vulkan proxy (`libvulkan_radv_fsr.so`) implementing **EASU** (*Edge-Adaptive Spatial Upsampling*) and **RCAS** (*Robust Contrast-Adaptive Sharpening*). It registers a single renderer entry named **`RADV-Xclipse`** via both ZalithLauncher `RendererPlugin-v2` (`fclPlugin_V2`) and legacy `fclPlugin` manifest metadata.

```mermaid
flowchart LR
    MC1["MC Java 26.2+<br/>(Native Vulkan / Sodium Vulkan)"] --> LVK["Launcher Vulkan Loader"]
    MC2["MC Java <= 26.1 &amp; Iris Shaders<br/>(Desktop OpenGL)"] --> ZINK["Mesa Zink<br/>(libEGL_mesa.so or bundled<br/>libOSMesa.so / libEGLBridge.so)"]
    LVK --> SHIM["libvulkan_radv_fsr.so<br/>(In-Process FSR 1.0 ICD + Core Proxy)"]
    ZINK --> SHIM
    SHIM --> RADV["libvulkan_radeon.so<br/>(JimVulkan/radv-xclipse)"]
    RADV --> GPU["Samsung Xclipse GPU<br/>(530 / 540 / 550 / 920 / 940 / 950 / 960)"]
```

### Packaged Native Libraries (`arm64-v8a`)

| Library | Role |
| :--- | :--- |
| `libvulkan_radv_fsr.so` | Dual-export Vulkan ICD + Core proxy wrapping `libvulkan_radeon.so` with precompiled FSR 1.0 EASU/RCAS compute pipelines, swapchain remapping, zero-overhead hook bypassing on native `HAL_ANB`, hot-reload configuration, and shader cache management (does not invasively patch upstream `radv-xclipse`). |
| `libvulkan_radeon.so` | Upstream Mesa 3D RADV Vulkan driver for Samsung Xclipse GPUs (`JimVulkan/radv-xclipse`, PGO + ThinLTO, Vulkan `1.4.370`). |
| `libgpu_probe.so` | Lightweight JNI hardware detector querying system/RADV Vulkan properties and `arm64-v8a` ELF alignment for the companion UI. |
| `libhardware.so` | Clean-room AOSP Hardware Abstraction Layer stub loaded only when a device namespace lacks a system `libhardware.so`. |

> Optional 16 KB-aligned Mesa Zink libraries (`libOSMesa.so`, `libEGLBridge.so`) are bundled automatically when staged in `prebuilt/arm64-v8a/zink/`; otherwise Gradle omits non-16 KB binaries and configures the launcher to use its built-in `libEGL_mesa.so` (`opengles3_desktopgl_zink_kopper`).

### Pinned Upstream Stack

Locked in [`UPSTREAM_LOCK.json`](UPSTREAM_LOCK.json):

| Component | Upstream Repository | Locked Version / Tag | Commit SHA |
| :--- | :--- | :--- | :--- |
| RADV Vulkan Driver | [`JimVulkan/radv-xclipse`](https://github.com/JimVulkan/radv-xclipse) | `v2.0.0` (Vulkan `1.4.370`, Mesa `27.0.0-devel-lto`) | `27c7d7cb80bb` |
| Renderer Plugin DSL | [`ZalithLauncher/RendererPlugin-v2`](https://github.com/ZalithLauncher/RendererPlugin-v2) | `1.0.1` *(build-time only)* | `1591ff84c3dd` |
| FidelityFX FSR 1.0 | [`GPUOpen-Effects/FidelityFX-FSR`](https://github.com/GPUOpen-Effects/FidelityFX-FSR) | `v1.0.2` | `a21ffb8f6c13` |
| Mesa Zink Reference | [`mesa/mesa`](https://gitlab.freedesktop.org/mesa/mesa) | `mesa-26.3.3` | `995ba814553d` |

---

## Supported GPUs & Default Tuning

The plugin detects your Xclipse GPU via Vulkan device info and sysfs/SoC fallbacks, applying per-GPU defaults automatically:

| GPU | Exynos SoC | Architecture (GFX ISA) | Default FSR Scale | Default RCAS | Auto Driver Tuning |
| :--- | :--- | :--- | :---: | :---: | :--- |
| **Xclipse 530** | Exynos 1480 | RDNA 2 (`GFX10.3`) | `0.59` (Balanced) | `0.80` | `Mesh`, `nircache` |
| **Xclipse 540** | Exynos 1580 | RDNA 3 (`GFX11`) | `0.67` (Quality) | `0.80` | `NOPF`, `Mesh`, `nircache` |
| **Xclipse 550** | Exynos 1680 | RDNA 3.5 (`GFX11.5`) | `0.67` (Quality) | `0.80` | `NOPF`, `Mesh`, `nircache` |
| **Xclipse 920** | Exynos 2200 | RDNA 2 (`GFX10.3`) | `0.67` (Quality) | `0.80` | `PACE`, `Mesh`, `nircache` |
| **Xclipse 940** | Exynos 2400 / 2400e | RDNA 3 (`GFX11`) | `0.77` (Ultra Quality) | `0.90` | `NOPF`, `Mesh`, `nircache` |
| **Xclipse 950** | Exynos 2500 | RDNA 3.5 (`GFX11.5`) | `0.77` (Ultra Quality) | `0.90` | `Safe RT`, `NOPF`, `Mesh`, `nircache` |
| **Xclipse 960** | Exynos 2600 | RDNA 4 (`GFX12`) | `0.77` (Ultra Quality) | `0.90` | `Safe RT`, `NOPF`, `Mesh`, `nircache` |

> **Non-Xclipse GPUs**: Adreno, Mali, Immortalis, PowerVR, and other non-Xclipse GPUs are **not** supported by RADV. Please select System Vulkan or another driver in your launcher.

---

## Key Features

- **AMD FidelityFX™ FSR 1.0 (EASU + RCAS)**:
  - Precompiled **FP16 Wave32** SPIR-V compute shaders with automatic **FP32 fallback** (no runtime `libshaderc` overhead).
  - Presets: **Ultra Quality** (`77%`), **Quality** (`67%`), **Balanced** (`59%`), **Performance** (`50%`), **RCAS-Only** (`100%`), plus custom render scale (`50%–100%`) and RCAS sharpness (`0.00–2.00`, with a halo caution banner below `0.25`).
  - Real `ANativeWindow` swapchains stay at **100%** native resolution: Mesa Zink / Kopper (`VkSwapchainKHR`) renders to virtual downscaled offscreen images (full EASU + RCAS), while Android Native Vulkan (`HAL_ANB`, MC 26.2+) defaults to native-extent `RCAS-Only` unless `RADV_FSR_HAL_FORCE_SCALE=1` is set, with `SRGB` / non-`STORAGE` fallbacks and thread-safe lock-free config snapshots.
- **Low-Overhead Native Vulkan Hot Path (`v2.0.0`)**:
  - Partitioned device-hook dispatch bypasses **46 `kUpscaleOnly` hooks** (`upscaleHooks=0`) inside `vkGetDeviceProcAddr` on default `HAL_ANB` sessions, while preserving safe fallbacks for mixed `vkGetInstanceProcAddr` / `vkGetDeviceProcAddr` callers.
  - Lock-free thread-local command-buffer cache (`GetCommandBufferRaw`), seqlock-backed `DeviceFastCache`, `halWsiImageFast_` miss filtering, lazy `dynamicStateDirty` reset, and single-lock present/release fast paths minimize CPU overhead per draw and per frame.
- **Variable-Rate Shading (VRS)**: `Off`, `2×1` (balanced), and `2×2` (max FPS) mapped to native Xclipse hardware per-draw VRS (`RADV_XCLIPSE_VRS`, keeping HUD text and cutouts at `1×1`; legacy `RADV_FORCE_VRS` is translated automatically without overriding explicit `RADV_XCLIPSE_VRS` values).
- **One-Tap Quick Profiles**: **Balanced**, **Max FPS** (preserves `Native Vulkan` with FSR disabled when `Native Vulkan` is already selected), **Iris Shaders** (switches backend to Kopper Zink), and **Safe Mode**.
- **Advanced RADV & Zink Controls**: Backend mode (`Auto` / `Native Vulkan` / `Kopper Zink`), WSI present mode (`mailbox`, `fifo`, `immediate`, `relaxed`), OpenGL/GLSL version overrides (`4.6`–`3.3` or `auto`), `SAFE_RT`, `NOPF`, `PACE`, Mesh Shaders, `PBB` (`auto` / upstream / force on), unsigned `BC6H → RGBA16F`, bottleneck telemetry (`RADV_XCLIPSE_PERF`), driver log level, static `allow_glsl_compat_shaders=true` default, strict boolean/`auto` driconf normalization (`mesa_glthread`, `allow_glsl_compat_shaders`), and custom `RADV_PERFTEST` / `RADV_DEBUG` / `ZINK_DEBUG` flags.
- **SELinux-Safe Hot-Reload Config**: Persists to `/sdcard/Android/media/com.radvxclipse.renderer/radv_fsr.cfg` via in-place writes (avoiding Android 15+ MediaProvider FUSE churn), watches external edits, self-heals deleted files, preserves extra keys during partial imports, and detects same-second edits via content comparison.
- **Mesa Shader Disk Cache Management**: Toggle disk caching, inspect driver-reported cache usage against the `1.00 GB` limit, refresh cache status, auto-prune caches exceeding the configured limit on launch, and clear cached shaders (automatically scheduling a deferred clear on the next launch when stored in launcher-private storage).
- **Import / Export & Diagnostics**: Export profiles as JSON, import JSON or `radv_fsr.cfg` via Android **Storage Access Framework (SAF)**, and copy a formatted hardware/config diagnostic report.
- **Material 3 Expressive Companion App**: Adaptive phone and tablet two-pane layout, Dynamic Color (Android 12+), Light/Dark/System themes, in-app GitHub release checker (with optional pre-release channel), and complete **English**, **Tiếng Việt**, and **简体中文** localization.
- **Android 15+ 16 KB Page-Size Ready**: Every packaged `arm64-v8a` ELF shared library and APK ZIP entry is verified for 16 KB alignment at build time.

---

## Real-Device Verification

Tested on physical **Samsung Galaxy A56 (`SM-A566B`)** hardware:

| Parameter | Observed Result |
| :--- | :--- |
| **Device / SoC / OS** | Samsung Galaxy A56 (`SM-A566B`) • Exynos 1580 (`s5e8855`) • **Xclipse 540** • Android 17 (API 37) |
| **Launcher & Game** | Zalith Launcher 2 (`v2.9.3`), Internal Java `25.0.5.1`, *Minecraft: Java Edition* `26.4.1` (`Fabric 0.20.1`, 16 mods incl. Sodium `0.9.4`, Iris `1.12.5`, ImmediatelyFast `1.18.1`, ModernFix `5.27.21`, Lithium `0.27.1`) |
| **Active Driver** | `Vulkan 1.4.370 radv Mesa 27.0.0-devel-lto (git-27c7d7cb80)` (`RADV ARIEL`, `231` device extensions) |
| **Shim Path & Scaling** | `wsi=HAL_ANB`, `upscaleHooks=0` (46 hooks bypassed), `RCAS-Only 2340×1080` (`1.00x pixel density`, `directStorage=1`, `FP16/Wave32`), `mailbox`, `VRS=off`, `NOPF=1`, `MESH=1`, `nircache` |
| **In-Game Performance** | **64–81 FPS** (`p50`: `73–97 FPS`, `p98`: `30–43 FPS`, `p99.5`: `28–34 FPS`) while continuously flying across newly generated terrain (`Render Distance 6`, `Alloc rate 190–240 MiB/s`; initial spawn burst `25 FPS`) |
| **GPU & Thermals** | Avg **`1216.5 MHz`** (peak **`1300 MHz`**, `gpu_siop_max_clock` uncapped), avg GPU busy `67.8%`, GPU TMU `65–83 °C` (avg `77.6 °C`), AP `54.0–61.9 °C` (avg `59.2 °C`), SKIN `40.6–46.2 °C` (avg `43.6 °C`) |
| **Stability & Cache** | **0** `VK_ERROR`, **0** `SIGSEGV`, **0** `FATAL`, **0** `ANR` across a 10-minute session (`7 min` active foreground flight + `3 min` Always On Display lock); shader disk cache populated from `0` to `106` Fossilize files (`6.25 MiB` total) |

---

## Installation & Usage

### Requirements
- **Device**: Samsung smartphone/tablet with an **Exynos Xclipse GPU** (530–960) running **Android 8.0+ (API 26+)**, `arm64-v8a`.
- **Launcher**: One of the compatible launchers below.

### Compatible Launchers

| Launcher | Recognized Package IDs |
| :--- | :--- |
| **Fold Craft Launcher (FCL)** | `com.tungsten.fcl`, `.debug`, `.dev`, `.canary` |
| **Zalith Launcher (ZL)** | `com.movtery.zalithlauncher`, `.debug` |
| **Zalith Launcher 2 (ZL2)** | `com.movtery.zalithlauncher.v2` (`.debug`, `.canary`), `com.movtery.zalithlauncher2` (`.debug`, `.canary`) |

### Quick Start
1. Download and install the latest `RADV-Xclipse-<version>-arm64-v8a.apk` from [Releases](https://github.com/NgocDuc2010/RADV-Xclipse-Renderer-Plugin/releases).
2. Open **RADV-Xclipse Renderer** once to verify your detected Xclipse GPU, loaded native libraries, and initialize `/sdcard/Android/media/com.radvxclipse.renderer/radv_fsr.cfg` with recommended defaults.
3. Adjust FSR 1.0, VRS, or quick profiles if desired (changes auto-sync immediately and can be hot-reloaded in-game).
4. Open **FCL / ZL / ZL2** → **Renderer Settings** and select **`RADV-Xclipse`**.

---

## Configuration Reference (`radv_fsr.cfg`)

Settings are stored at `/sdcard/Android/media/com.radvxclipse.renderer/radv_fsr.cfg` (or app-private external storage if shared media storage is unavailable) and can be edited from the app or externally.

<details>
<summary><b>Click to expand all supported keys &amp; values</b></summary>

| Key | Accepted Values | Notes |
| :--- | :--- | :--- |
| `RADV_BACKEND_MODE` | `auto`, `vulkan`, `zink` | `auto` selects Vulkan for MC 26.2+ and Zink for OpenGL / Iris Shaders |
| `MESA_VK_WSI_PRESENT_MODE` | `mailbox`, `fifo`, `immediate`, `relaxed` | Swapchain presentation mode |
| `MESA_GL_VERSION_OVERRIDE` | `4.6`, `4.5`, `4.3`, `3.3`, `auto` | Desktop OpenGL version override for Zink |
| `MESA_GLSL_VERSION_OVERRIDE` | `460`, `450`, `430`, `330`, *(empty)* | Paired GLSL version override (empty or `auto` uses driver default) |
| `MESA_SHADER_CACHE_DISABLE` | `0`, `1` | `0` enables Mesa disk shader cache (1 GB max) |
| `RADV_FSR_ENABLE` | `0`, `1` | Enables/disables FSR 1.0 proxy upscaling |
| `RADV_FSR_SCALE` | `0.50`–`1.00`, `auto` | Render resolution multiplier (`0.77`, `0.67`, `0.59`, `0.50`, `1.00` = RCAS-Only). Full EASU+RCAS virtual scaling applies on Mesa Zink / Kopper (`VkSwapchainKHR`); Android Native Vulkan (`HAL_ANB`, e.g., MC 26.2+) defaults to native-extent `RCAS-Only` unless `RADV_FSR_HAL_FORCE_SCALE=1` is explicitly set (avoids offscreen full-res → downscale blit → EASU upscale penalty). |
| `RADV_FSR_SHARPNESS` | `0.00`–`2.00`, `auto` | AMD RCAS stops (`0.00` sharpest, `2.00` softest; default `0.80` or `0.90` on 940–960) |
| `RADV_FSR_FP16` | `0`, `1` | Uses FP16 Wave32 compute shaders when supported (automatic FP32 fallback) |
| `RADV_XCLIPSE_VRS` | `off`, `2x1`, `2x2` | Native Xclipse hardware per-draw VRS on depth-tested 3D draws (keeps UI text and cutouts at 1×1; legacy `RADV_FORCE_VRS` is translated/unset on Xclipse) |
| `RADV_XCLIPSE_SAFE_RT` | `0`, `1`, `auto` | Hides ray tracing extensions (default `1` on Xclipse 950 / 960) |
| `RADV_XCLIPSE_PACE` | `0`, `1`, `2`, `auto` | Throttles uncapped GPU submits (default `1` on Xclipse 920) |
| `RADV_XCLIPSE_NOPF` | `0`, `1`, `auto` | Disables shader/descriptor prefetching to prevent GPU hangs (default `1` on Xclipse 540, 550, 940, 950, 960) |
| `RADV_XCLIPSE_MESH` | `0`, `1`, `auto` | Enables `VK_EXT_mesh_shader` (default `1` on all 7 Xclipse GPUs in `v2.0.0`) |
| `RADV_XCLIPSE_PBB` | `auto`, `0`, `1` | Primitive Batch Binning (`auto` = per-GPU driver default, `0` = upstream, `1` = force on Xclipse 960; tuned for 4K) |
| `RADV_XCLIPSE_BC6H_RGBA16F` | `0`, `1` | Decodes unsigned BC6H HDR textures to RGBA16F |
| `RADV_XCLIPSE_LOG` | `0`, `1`, `2` | Driver log level (`0` off, `1` basic, `2` verbose) |
| `RADV_XCLIPSE_PERF` | `0`, `1` | Logs GPU/CPU bottleneck telemetry to logcat |
| `RADV_PERFTEST` | comma-separated flags, `auto` | e.g., `nircache`, `sam`, `nosam`, `dccmsaa`, `nggc` (`transfer_queue` moved to `RADV_EXPERIMENTAL`) |
| `RADV_EXPERIMENTAL` | comma-separated flags | Experimental Mesa 27 flags (e.g., `transfer_queue`, `sparse`; preservable extra key, not set by UI) |
| `RADV_DEBUG` | comma-separated flags | Custom Mesa RADV debug flags |
| `ZINK_DEBUG` | comma-separated flags | Custom Mesa Zink debug flags (applied on Vulkan init; launcher env overrides early Zink screen init) |
| `RADV_SHADER_CACHE_CLEAR_EPOCH` | integer `>= 0` | Monotonic epoch used to trigger deferred shader cache clears |

**Preservable Extra Keys** (retained across UI edits when present in `radv_fsr.cfg` or imported profiles):
`RADV_XCLIPSE_LLC`, `RADV_XCLIPSE_TFQ`, `RADV_XCLIPSE_DCC`, `RADV_XCLIPSE_DCC_SMALL`, `RADV_XCLIPSE_DBFLUSH`, `RADV_XCLIPSE_RBCLEAN`, `RADV_XCLIPSE_ZPP`, `RADV_XCLIPSE_PERFMOD`, `RADV_XCLIPSE_BC5_ALIAS`, `RADV_XCLIPSE_BC7_ALIAS`, `RADV_XCLIPSE_BC7SRGB_RGBA8`, `RADV_XCLIPSE_BCSNORM_EXACT`, `RADV_XCLIPSE_BC4_BC3`, `RADV_XCLIPSE_BC7_ASTC`, `RADV_XCLIPSE_FILTER3D`, `RADV_XCLIPSE_FILTER16`, `RADV_XCLIPSE_NO_BC_EMU`, `RADV_XCLIPSE_KILL`, `RADV_XCLIPSE_ANTILAG`, `RADV_XCLIPSE_FG`, `RADV_XCLIPSE_FG_TARGET`, `RADV_XCLIPSE_DLC`, `RADV_XCLIPSE_BC_CACHE`, `RADV_XCLIPSE_UF`, `RADV_XCLIPSE_PAL_HEAPS`, `RADV_XCLIPSE_MTYPE`, `RADV_XCLIPSE_LDS128`, `RADV_XCLIPSE_LICM`, `RADV_XCLIPSE_RUNROLL`, `RADV_XCLIPSE_CSATOMW32`, `RADV_XCLIPSE_BVH8`, `RADV_EXPERIMENTAL`, `RADV_FSR_HAL_FORCE_SCALE`, `MESA_GRALLOC_LINEAR`, `MESA_VK_WSI_FORMAT_FILTER`, `MESA_SHADER_CACHE_DIR`, `MESA_SHADER_CACHE_MAX_SIZE`, `MESA_DISK_CACHE_SINGLE_FILE`, `MESA_DISK_CACHE_COMBINE_RW_WITH_RO_FOZ`, `MESA_DISK_CACHE_DATABASE`, `mesa_glthread`, `allow_glsl_compat_shaders`.

</details>

---

## Build From Source

### Prerequisites (Windows / Linux / macOS)
- **Android SDK** (`ANDROID_HOME` or `ANDROID_SDK_ROOT`) with `platforms;android-35` and `build-tools`
- **Android NDK r29** (pinned version `29.0.14206865`, via `ANDROID_NDK_HOME`)
- **CMake `3.31.6`** & **Ninja**
- **JDK 21**
- **Python 3.10+** (`mako`, `pyyaml`, and `packaging` required only if cross-compiling Mesa/RADV from source)
- **Vulkan SDK / SPIR-V Tools**: `glslangValidator >= 12.2`, `spirv-opt`, and `spirv-val`

### Build Steps

> On Linux/macOS, substitute `python3` for `python` and `./gradlew` for `.\gradlew.bat`.

```powershell
# 1. Stage 16 KB-aligned libvulkan_radeon.so prebuilt (omit --radv-only to also fetch optional Mesa Zink, or run --zink-only separately)
python scripts/fetch_prebuilts.py --radv-only

# 2. Validate precompiled FSR 1.0 SPIR-V shaders (use --check or regenerate when editing .comp files)
python scripts/compile_shaders.py --validate-only

# 3. Compile, strip, and verify libvulkan_radv_fsr.so -> prebuilt/arm64-v8a/
python scripts/build_shim.py

# 4. Run unit tests, build Debug & Release APKs, and execute Android Lint
cd android-app
.\gradlew.bat testDebugUnitTest assembleDebug assembleRelease lintDebug

# 5. Validate RendererPlugin-v2 metadata, exports, and 16 KB ELF/ZIP alignment
cd ..
python scripts/validate_plugin_manifest.py --strict --apk android-app/app/build/outputs/apk-export/release/RADV-Xclipse-2.0.0-arm64-v8a.apk
```

See [docs/PREBUILTS_ZINK_GUIDE.md](docs/PREBUILTS_ZINK_GUIDE.md) for offline archive staging, environment variables, and manual download fallback URLs.

### Release Signing
Release APKs fall back to the local debug key unless you supply signing credentials via Gradle properties or environment variables:
- `RADV_KEYSTORE_FILE`
- `RADV_KEYSTORE_PASSWORD`
- `RADV_KEY_ALIAS`
- `RADV_KEY_PASSWORD`
- `RADV_REQUIRE_RELEASE_SIGNING=true` *(optional strict CI guard)*

### Cloud Build (GitHub Actions)
[`.github/workflows/build-native.yml`](.github/workflows/build-native.yml) automatically validates FSR 1.0 SPIR-V shaders on pushes/PRs touching shader sources and supports manual `workflow_dispatch` builds of `JimVulkan/radv-xclipse` (`libvulkan_radeon.so`, API 34 `arm64-v8a`, optional PGO + ThinLTO) on `ubuntu-latest`.

---

## Project Structure

```text
.
├── .github/workflows/
│   └── build-native.yml           # Shader validation & cloud RADV build workflow
├── android-app/                   # Kotlin + Jetpack Compose M3 plugin app (RendererPlugin-v2)
│   └── app/src/
│       ├── main/
│       │   ├── cpp/               # JNI GPU probe & clean-room libhardware stub
│       │   ├── java/              # UI, ViewModel, config sync, cache & update repositories
│       │   └── res/               # Adaptive icons, themes & EN/VI/ZH-CN string resources
│       └── test/                  # JVM unit tests (CoreLogicUnitTest)
├── docs/
│   └── PREBUILTS_ZINK_GUIDE.md    # Prebuilts & Mesa Zink staging reference
├── native/
│   ├── fsr1-shim/                 # In-process FSR 1.0 Vulkan ICD + Core proxy (C++20)
│   │   ├── generated/             # Precompiled SPIR-V header (fsr1_shaders_spv.h)
│   │   └── src/                   # Hooks, WSI/swapchain, render/transfer remap & config
│   └── shaders/                   # AMD FidelityFX FSR 1.0 GLSL compute shaders & FFX headers
├── prebuilt/arm64-v8a/            # Staging folder for stripped .so binaries (gitignored)
├── scripts/                       # Cross-platform build, shader, fetch, ELF & manifest tools
├── upstream/                      # Source checkout boundaries (tracked via UPSTREAM_LOCK.json)
├── LICENSE                        # Apache License 2.0
├── THIRD_PARTY_NOTICES.md         # Third-party attributions & MIT license text
└── UPSTREAM_LOCK.json             # Pinned upstream commit SHAs & tags
```

---

## Troubleshooting & FAQ

<details>
<summary><b>Why doesn't the plugin work on Snapdragon Adreno or MediaTek Mali?</b></summary>
<br/>
RADV is an AMD RDNA Vulkan driver adapted specifically for Samsung Exynos Xclipse GPUs. Non-Xclipse devices should use System Vulkan, Turnip (Adreno), or Panfrost (Mali) in their launcher.
</details>

<details>
<summary><b>Minecraft Java &lt;= 26.1 / Iris Shaders vs. Minecraft Java 26.2+</b></summary>
<br/>
Leave <b>Rendering Backend</b> on <code>Auto</code> (or pick the <b>Iris Shaders</b> profile for OpenGL shaderpacks). Minecraft 26.2+ with native Vulkan routes directly to <code>libvulkan_radv_fsr.so</code>, while OpenGL versions and Iris Shaders route through Mesa Zink first.
</details>

<details>
<summary><b>HUD text or hotbar icons look overly sharp or have bright halos</b></summary>
<br/>
Lower RCAS values sharpen <i>more</i> aggressively. Keep <b>RCAS Sharpness</b> at <code>0.80–1.00</code> (values below <code>0.25</code> can cause visible halos on Minecraft HUD elements).
</details>

<details>
<summary><b>Crashes when enabling ray-tracing mods on Xclipse 950 / 960</b></summary>
<br/>
Keep <b>Safe RT</b> enabled by default on Xclipse 950 and 960 when running untested ray-tracing shaders. RADV-Xclipse <code>v2.0.0</code> brings working ray tracing on the 950 and 960, so you can toggle Safe RT off to test compatible RT shaders once verified.
</details>

<details>
<summary><b>Shader Cache says "Clear scheduled" instead of clearing immediately</b></summary>
<br/>
Some launchers store Mesa shader caches inside app-private storage that external apps cannot access directly. When triggered, the plugin increments <code>RADV_SHADER_CACHE_CLEAR_EPOCH</code> in <code>radv_fsr.cfg</code>, and <code>libvulkan_radv_fsr.so</code> wipes the cache automatically on the next game launch.
</details>

<details>
<summary><b>Slow chunk loading or stuttering in Minecraft 26.x Native Vulkan (Fabric + Sodium)</b></summary>
<br/>
<ul>
  <li><b>Java Heap Allocation</b>: Allocate <b>2.5–3 GB</b> JVM heap on <b>8 GB RAM</b> phones (avoid over-allocating to prevent Android zRAM/swap thrashing and <code>onLowMemory</code> events), or <b>3–4 GB</b> on 12 GB+ devices with heavy modpacks.</li>
  <li><b>Sodium Chunk Builder Threads</b>: On Android, Oshi CPU probing can fail (<code>OshiLibcFunctionsStub</code>) and leave Sodium at only 2 worker threads on <code>Default</code>. Set <b>Chunk Update Threads</b> manually (e.g., <code>3–4</code> on octa-core Exynos SoCs).</li>
  <li><b>FSR on Native Vulkan (<code>HAL_ANB</code>)</b>: Setting <code>RADV_FSR_ENABLE=0</code> yields the lowest submit overhead (1× submit/frame) and coolest thermals. When <code>RADV_FSR_ENABLE=1</code>, the shim safely runs native-extent <code>RCAS-Only</code> by default (use the launcher's resolution scale slider for true 3D resolution scaling on Native Vulkan, or opt in to virtual downscale with <code>RADV_FSR_HAL_FORCE_SCALE=1</code>).</li>
  <li><b>Present Mode &amp; Thermals</b>: Prefer <code>mailbox</code> (default in <b>Max FPS</b>) over <code>immediate</code> to avoid uncapped GPU spikes and rapid CPU thermal throttling during chunk generation.</li>
  <li><b>Shader Cache Warmup</b>: First launch after clearing shader cache compiles pipelines on the fly; revisit chunks once cached for smoother frame times.</li>
</ul>
</details>

<details>
<summary><b>Legacy OpenGL / Zink note for Xclipse 530 / 540 / 550</b></summary>
<br/>
<code>JimVulkan/radv-xclipse v2.0.0</code> removed the optional <code>VK_EXT_external_memory_host</code> extension on Xclipse 530, 540, and 550. Older bundled Mesa Zink builds (such as Mesa 25.1.1) may reference that extension optionally; prefer your launcher's built-in <code>libEGL_mesa.so</code> or an updated 16 KB-aligned Zink build when playing Minecraft Java &lt;= 26.1 or Iris Shaders.
</details>

<details>
<summary><b>How do I report a bug?</b></summary>
<br/>
Open <b>Settings → Copy Diagnostic Report</b> in the companion app and attach the report along with your device model, Android version, launcher version, Minecraft version, and active mods/shaderpack.
</details>

---

## Acknowledgements

Full attribution details and license texts are listed in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).

| Project | Role | License |
| :--- | :--- | :--- |
| [`JimVulkan/radv-xclipse`](https://github.com/JimVulkan/radv-xclipse) | Samsung Xclipse RADV Vulkan driver (`libvulkan_radeon.so`) | MIT |
| [`Mesa3D (RADV & Zink)`](https://gitlab.freedesktop.org/mesa/mesa) | Core Vulkan driver & OpenGL-over-Vulkan translation | MIT |
| [`AMD FidelityFX FSR 1.0`](https://github.com/GPUOpen-Effects/FidelityFX-FSR) | EASU & RCAS upscaling shaders (`ffx_a.h`, `ffx_fsr1.h`) | MIT |
| [`ZalithLauncher/RendererPlugin-v2`](https://github.com/ZalithLauncher/RendererPlugin-v2) | Build-time Kotlin DSL (`dsl:1.0.1`) & plugin metadata spec | See notices |
| [`Fold Craft Launcher`](https://github.com/FCL-Team/FoldCraftLauncher) | Android Minecraft launcher plugin ecosystem | GPL-3.0 |
| [`Vera-Firefly/FCL-Mesa-Plugin`](https://github.com/Vera-Firefly/FCL-Mesa-Plugin) & [`GoyDevv/IronizedZink`](https://github.com/GoyDevv/IronizedZink) | Community Android Mesa Zink packaging references | See notices |
| [`Khronos glslang & SPIRV-Tools`](https://github.com/KhronosGroup/glslang) | Offline GLSL-to-SPIR-V shader compilation & validation | Apache-2.0 / BSD-3-Clause |

---

## License

This project is open-source under the **[Apache License, Version 2.0](LICENSE)**. Third-party components retain their respective licenses as documented in [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md).
