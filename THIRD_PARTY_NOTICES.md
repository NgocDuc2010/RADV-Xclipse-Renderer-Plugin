# Third-Party Notices

This project (`RADV-Xclipse Renderer Plugin`, licensed under the Apache License, Version 2.0) integrates, wraps, or distributes components from the following open-source projects:

---

## 1. AMD FidelityFX Super Resolution 1.0 (FSR 1)
- **Repository**: `https://github.com/GPUOpen-Effects/FidelityFX-FSR`
- **Covered Files**: `native/shaders/ffx/ffx_a.h`, `native/shaders/ffx/ffx_fsr1.h` (and precompiled SPIR-V bytecode derived from them in `native/fsr1-shim/generated/fsr1_shaders_spv.h`)
- **Copyright**: `Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.`; `Copyright (c) 2014 Michal Drobot` (for concepts used in "FLOAT APPROXIMATIONS" in `ffx_a.h`)
- **License**: MIT License (full text reproduced below)

## 2. Mesa3D / RADV-Xclipse (`JimVulkan/radv-xclipse`)
- **Repository**: `https://github.com/JimVulkan/radv-xclipse` (based on Mesa3D `https://gitlab.freedesktop.org/mesa/mesa`)
- **Locked Release**: `v2.0.0` (`27c7d7cb80bb`, Vulkan `1.4.370`, Mesa `27.0.0-devel-lto`)
- **Covered Component**: Prebuilt or source-compiled `libvulkan_radeon.so` (PGO + ThinLTO Android AArch64 Vulkan ICD)
- **License**: MIT License (Mesa3D project license and component-specific permissive licenses; see upstream Mesa `docs/license.rst` and `NOTICE.txt` in release artifacts — includes MIT, Zlib, BSD-2-Clause, BSD-3-Clause, and Apache-2.0 notices)

## 3. Mesa3D Zink (OpenGL-over-Vulkan) & FCL/ZalithLauncher Packaging
- **Upstream Mesa Repository**: `https://gitlab.freedesktop.org/mesa/mesa` — MIT License
- **Community Android Packaging References**:
  - `Vera-Firefly/FCL-Mesa-Plugin` (`https://github.com/Vera-Firefly/FCL-Mesa-Plugin`)
  - `GoyDevv/IronizedZink` (`https://github.com/GoyDevv/IronizedZink`)
- **Note**: Verify the license terms of any third-party prebuilt Zink APK/archive before redistributing extracted binaries.

## 4. ZalithLauncher `RendererPlugin-v2`
- **Repository**: `https://github.com/ZalithLauncher/RendererPlugin-v2`
- **Artifact**: `com.github.ZalithLauncher.RendererPlugin-v2:dsl:1.0.1` (**Gradle build-time only** — generates `@string/config` JSON at compile time; zero DSL bytecode is packaged in the APK)
- **License Notes**: The `RendererPlugin-v2` repository does not include a standalone root `LICENSE` file; its Gradle wrapper scripts carry Apache-2.0 headers, while the parent `ZalithLauncher` organization (`ZalithLauncher/ZalithLauncher`) is licensed under GNU GPL v3.0. Verify upstream licensing terms prior to redistributing derived plugin binaries.

## 5. Meson Build Subprojects (`libdrm`, `zlib`, `expat`)
- **`libdrm`** (`2.4.133`): MIT License
- **`zlib`** (`1.3.1`): Zlib License (Jean-loup Gailly and Mark Adler — notice reproduced below)
- **`expat`** (`2.5.0`): MIT License

## 6. Khronos Vulkan Headers / glslang / SPIRV-Tools (Build Toolchain)
- **Projects**: `KhronosGroup/Vulkan-Headers`, `KhronosGroup/glslang`, `KhronosGroup/SPIRV-Tools`
- **Licenses**: Apache-2.0 / BSD-3-Clause (used offline to compile GLSL compute shaders into SPIR-V C++ headers)

## 7. Android NDK LLVM Runtime, AOSP HAL ABI, Kotlin & AndroidX
- **Android NDK LLVM `libc++` / `libc++abi` / `libunwind`**: Apache License 2.0 with LLVM Exception (statically linked into `arm64-v8a` native libraries via `c++_static`)
- **AOSP `libhardware` / Vulkan HAL ABI (`android_hal_abi.h`, `android_native_buffer.h`, `hardware_stub.cpp`)**: Clean-room struct/constant definitions matching the Apache-2.0 Android Hardware Abstraction Layer ABI
- **Kotlin Standard Library & `kotlinx-serialization-json` (buildscript-only)**: Apache License 2.0
- **AndroidX Core / Lifecycle / Activity / Jetpack Compose & Material 3**: Apache License 2.0
- **Gradle Wrapper (`android-app/gradle/wrapper/gradle-wrapper.jar`)**: Apache License 2.0

---

## Full MIT License Text (Applies to AMD FidelityFX FSR 1.0 & Mesa3D Core)

```text
MIT License

Copyright (c) 2021 Advanced Micro Devices, Inc. All rights reserved.
Copyright (c) 2014 Michal Drobot (concepts used in "FLOAT APPROXIMATIONS")
Copyright (C) 1999-2007 Brian Paul and Mesa3D contributors.
Copyright (C) 2018-2026 Valve Corporation and RADV contributors.
Copyright (C) 2008-2026 The Khronos Group Inc.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

---

## Zlib License (`zlib` 1.3.1)

```text
Copyright (C) 1995-2024 Jean-loup Gailly and Mark Adler

This software is provided 'as-is', without any express or implied warranty.
In no event will the authors be held liable for any damages arising from the
use of this software.

Permission is granted to anyone to use this software for any purpose,
including commercial applications, and to alter it and redistribute it freely,
subject to the following restrictions:

1. The origin of this software must not be misrepresented; you must not claim
   that you wrote the original software. If you use this software in a product,
   an acknowledgment in the product documentation would be appreciated but is
   not required.
2. Altered source versions must be plainly marked as such, and must not be
   misrepresented as being the original software.
3. This notice may not be removed or altered from any source distribution.
```
