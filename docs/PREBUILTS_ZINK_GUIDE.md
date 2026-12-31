# Prebuilts & Mesa Zink Guide (Windows / Linux / macOS -> Android `arm64-v8a`)

## Dual Minecraft Rendering Backends

1. **MC Java 26.2+ (Native Vulkan / Sodium Vulkan)**:
   `Minecraft -> Launcher Vulkan Loader -> libvulkan_radv_fsr.so -> libvulkan_radeon.so`
2. **MC Java <= 26.1 & Iris Shaders (OpenGL via Mesa Zink)**:
   `Minecraft -> Mesa Zink (launcher libEGL_mesa.so or bundled libOSMesa.so / libEGLBridge.so) -> libvulkan_radv_fsr.so -> libvulkan_radeon.so`

## Staging `libvulkan_radeon.so` & Mesa Zink

Run `scripts/fetch_prebuilts.py` from the repository root:

```powershell
# Fetch both RADV-Xclipse (PGO + ThinLTO) and Mesa Zink
python scripts/fetch_prebuilts.py

# Fetch RADV only
python scripts/fetch_prebuilts.py --radv-only

# Fetch Mesa Zink only (optional custom repo)
python scripts/fetch_prebuilts.py --zink-only --zink-repo Vera-Firefly/FCL-Mesa-Plugin
```

Every `.so` staged into `prebuilt/arm64-v8a/` or `prebuilt/arm64-v8a/zink/` is verified for:
- ELF Magic (`\x7fELF`), `ELFCLASS64`, `ELFDATA2LSB`
- `e_type == ET_DYN` (shared library)
- `e_machine == EM_AARCH64` (`183`)
- **16 KB `PT_LOAD` alignment** (`p_align >= 0x4000`, `p_offset % 0x4000 == p_vaddr % 0x4000`) required for Android 15+ compatibility

## Manual Download Fallback URLs

If corporate proxies or GitHub rate limits block automatic downloads:
- **RADV-Xclipse (`libvulkan_radeon.so`)**:
  - Releases: `https://github.com/JimVulkan/radv-xclipse/releases/latest`
  - Import: `python scripts/fetch_prebuilts.py --radv-only --local-radv <downloaded.zip|libvulkan_radeon.so>`
- **Mesa Zink (`libOSMesa.so`, `libEGLBridge.so`)**:
  - `Vera-Firefly/FCL-Mesa-Plugin`: `https://github.com/Vera-Firefly/FCL-Mesa-Plugin/releases/latest`
  - Alternative: `https://github.com/GoyDevv/IronizedZink/releases/latest`
  - Import: `python scripts/fetch_prebuilts.py --zink-only --local-zink <downloaded.apk|.zip>`

## Typical FCL / ZalithLauncher Zink Environment Variables

When running Minecraft <= 26.1 or Iris Shaders over Zink, the Android plugin (`android-app/`) exports static defaults via `RendererPlugin-v2` `NormalEnv`, and `libvulkan_radv_fsr.so` applies user overrides from `/sdcard/Android/media/com.radvxclipse.renderer/radv_fsr.cfg`:
- `MESA_LOADER_DRIVER_OVERRIDE=zink`
- `GALLIUM_DRIVER=zink`
- `LIBGL_KOPPER_DRI2=1`
- `MESA_VK_WSI_PRESENT_MODE=mailbox` (static env default; `fifo`/`immediate`/`relaxed` applied in-process from `radv_fsr.cfg`)
- `LIB_MESA_NAME` / `LIB_EGL_NAME` (set automatically when 16 KB-aligned Zink libraries are bundled)
- `VULKAN_DRIVER` / `ZINK_VULKAN_DRIVER` / `RADV_FSR_BACKEND_LIB` pointing to `libvulkan_radv_fsr.so` and `libvulkan_radeon.so`
- Note: If `prebuilt/arm64-v8a/zink/` contains non-16 KB-aligned `.so` files (e.g. `p_align=0x1000`), Gradle automatically omits bundled Zink and falls back to the launcher-provided `libEGL_mesa.so` (`opengles3_desktopgl_zink_kopper`).

## Cloud Source Build (Without Local Linux)

Trigger `.github/workflows/build-native.yml` via GitHub Actions (`workflow_dispatch`) to compile `JimVulkan/radv-xclipse` on `ubuntu-latest` using NDK r29 (`29.0.14206865`), Meson, Ninja, and PGO + ThinLTO.
