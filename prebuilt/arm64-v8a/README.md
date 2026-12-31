# Prebuilt `arm64-v8a` Staging Directory

Binary `.so` files are intentionally excluded from Git (see `.gitignore`).

Populate this directory before building `android-app/`:

1. Fetch upstream `libvulkan_radeon.so` (and optional Mesa Zink libraries into `zink/`):
   ```powershell
   python scripts/fetch_prebuilts.py
   ```
   Use `--locked` to pin to the `radv-xclipse` tag recorded in `UPSTREAM_LOCK.json`.
2. Build the FSR 1.0 proxy shim (`libvulkan_radv_fsr.so`):
   ```powershell
   python scripts/build_shim.py
   ```

All staged `.so` files must be `arm64-v8a` ELF64 shared objects with 16 KB `PT_LOAD` alignment.
