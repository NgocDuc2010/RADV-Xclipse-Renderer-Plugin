#!/usr/bin/env python3
"""Build, strip, and verify libvulkan_radv_fsr.so (Android API 26 arm64-v8a)."""

import argparse
import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.dont_write_bytecode = True

_SCRIPTS_DIR = str(Path(__file__).resolve().parent)
if _SCRIPTS_DIR not in sys.path:
    sys.path.insert(0, _SCRIPTS_DIR)

from elf_utils import verify_elf64_arm64_so

if os.name == "nt":
    import winreg
else:
    winreg = None

REQUIRED_EXPORTS = (
    "HMI",
    "vk_icdGetInstanceProcAddr",
    "vk_icdNegotiateLoaderICDInterfaceVersion",
    "vk_icdGetPhysicalDeviceProcAddr",
    "vkGetInstanceProcAddr",
    "vkGetDeviceProcAddr",
    "vkCreateInstance",
    "vkEnumerateInstanceExtensionProperties",
    "vkEnumerateInstanceLayerProperties",
    "vkEnumerateInstanceVersion",
)

ALLOWED_NEEDED_LIBS = {"libc.so", "libdl.so", "liblog.so", "libm.so"}


def find_repo_root(start: Path) -> Path:
    cur = start.resolve()
    for candidate in [cur, *cur.parents]:
        if (candidate / "android-app").is_dir() and (candidate / "native").is_dir():
            return candidate
    return Path(__file__).resolve().parent.parent


def read_win_reg_env(name: str) -> list[str]:
    if winreg is None:
        return []
    results: list[str] = []
    locations = [
        (winreg.HKEY_CURRENT_USER, r"Environment"),
        (
            winreg.HKEY_LOCAL_MACHINE,
            r"SYSTEM\CurrentControlSet\Control\Session Manager\Environment",
        ),
    ]
    for hive, subkey in locations:
        try:
            with winreg.OpenKey(hive, subkey) as key:
                value, _ = winreg.QueryValueEx(key, name)
                if isinstance(value, str) and value.strip():
                    results.append(winreg.ExpandEnvironmentStrings(value.strip()))
        except OSError:
            continue
    return results


def get_env_candidates(name: str) -> list[str]:
    vals: list[str] = []
    cur = os.environ.get(name, "").strip()
    if cur:
        vals.append(cur)
    vals.extend(read_win_reg_env(name))
    deduped: list[str] = []
    seen: set[str] = set()
    for val in vals:
        norm = os.path.normcase(val)
        if norm not in seen:
            seen.add(norm)
            deduped.append(val)
    return deduped


def get_registry_path_dirs() -> list[Path]:
    if os.name != "nt":
        return []
    dirs: list[Path] = []
    for raw_path in read_win_reg_env("Path"):
        for entry in raw_path.split(os.pathsep):
            entry = entry.strip().strip('"')
            if entry:
                dirs.append(Path(entry))
    return dirs


def read_local_properties(repo_root: Path) -> dict[str, str]:
    props: dict[str, str] = {}
    lp = repo_root / "android-app" / "local.properties"
    if not lp.is_file():
        return props
    try:
        for raw in lp.read_text(encoding="utf-8", errors="replace").splitlines():
            line = raw.strip()
            if not line or line.startswith("#") or "=" not in line:
                continue
            k, v = line.split("=", 1)
            v = (
                v.strip()
                .replace(r"\\", "\\")
                .replace(r"\:", ":")
                .replace(r"\ ", " ")
                .replace(r"\=", "=")
            )
            if v:
                props[k.strip()] = v
    except OSError:
        pass
    return props


def sdk_roots() -> list[Path]:
    roots: list[Path] = []
    lp = read_local_properties(find_repo_root(Path(__file__)))
    if "sdk.dir" in lp:
        roots.append(Path(lp["sdk.dir"]))
    for key in ("ANDROID_HOME", "ANDROID_SDK_ROOT"):
        for val in get_env_candidates(key):
            roots.append(Path(val))
    local_app = os.environ.get("LOCALAPPDATA", "")
    if local_app:
        roots.append(Path(local_app) / "Android" / "Sdk")
    if os.name == "nt":
        roots.append(Path("C:/Android/Sdk"))
    if sys.platform == "darwin":
        roots.append(Path.home() / "Library" / "Android" / "sdk")
    roots.append(Path.home() / "Android" / "Sdk")
    deduped: list[Path] = []
    seen: set[str] = set()
    for p in roots:
        norm = os.path.normcase(str(p))
        if norm not in seen:
            seen.add(norm)
            deduped.append(p)
    return deduped


def find_ndk() -> Path:
    candidates: list[Path] = []
    lp = read_local_properties(find_repo_root(Path(__file__)))
    if "ndk.dir" in lp:
        candidates.append(Path(lp["ndk.dir"]))
    for key in ("ANDROID_NDK_HOME", "ANDROID_NDK_ROOT", "NDK_HOME"):
        for val in get_env_candidates(key):
            candidates.append(Path(val))
    blocked_errors: list[str] = []
    for sdk in sdk_roots():
        ndk_dir = sdk / "ndk"
        try:
            if ndk_dir.is_dir():
                for child in sorted(
                    (p for p in ndk_dir.iterdir() if p.is_dir()),
                    key=lambda p: tuple(int(x) for x in re.findall(r"\d+", p.name)),
                    reverse=True,
                ):
                    candidates.append(child)
        except PermissionError as exc:
            blocked_errors.append(f"{ndk_dir}: {exc}")
            continue
        except OSError:
            continue

    seen: set[str] = set()
    fallback_ndk: Path | None = None
    for cand in candidates:
        try:
            resolved = cand.resolve()
            norm = os.path.normcase(str(resolved))
            if norm in seen or not resolved.is_dir():
                continue
            seen.add(norm)
            tc = resolved / "build" / "cmake" / "android.toolchain.cmake"
            if tc.is_file():
                with tc.open("rb") as fh:
                    fh.read(16)
                rev_text = resolved.name
                src_props = resolved / "source.properties"
                if src_props.is_file():
                    for line in src_props.read_text(encoding="utf-8", errors="replace").splitlines():
                        if line.startswith("Pkg.Revision"):
                            rev_text = line.split("=", 1)[-1].strip()
                            break
                nums = tuple(int(x) for x in re.findall(r"\d+", rev_text))
                if nums and nums[0] == 29:
                    return resolved
                if fallback_ndk is None:
                    fallback_ndk = resolved
        except PermissionError as exc:
            blocked_errors.append(f"{cand}: {exc}")
            continue
        except OSError:
            continue

    if fallback_ndk is not None:
        return fallback_ndk
    if blocked_errors:
        raise PermissionError(
            "Access denied reading Android NDK candidates: " + "; ".join(blocked_errors)
        )
    raise FileNotFoundError("Android NDK not found. Set ANDROID_NDK_HOME to NDK r29.")


def find_host_llvm_bin(ndk: Path) -> Path:
    prebuilt = ndk / "toolchains" / "llvm" / "prebuilt"
    if not prebuilt.is_dir():
        raise FileNotFoundError(f"LLVM prebuilt directory not found: {prebuilt}")
    if os.name == "nt":
        preferred = ("windows-x86_64", "linux-x86_64", "darwin-arm64", "darwin-x86_64")
    elif sys.platform == "darwin":
        preferred = ("darwin-arm64", "darwin-x86_64", "linux-x86_64", "windows-x86_64")
    else:
        preferred = ("linux-x86_64", "darwin-arm64", "darwin-x86_64", "windows-x86_64")
    for tag in preferred:
        cand = prebuilt / tag / "bin"
        if cand.is_dir():
            return cand
    for child in prebuilt.iterdir():
        cand = child / "bin"
        if cand.is_dir():
            return cand
    raise FileNotFoundError(f"LLVM bin directory not found under {prebuilt}")


def find_executable(name: str, extra_dirs: list[Path]) -> Path:
    which_hit = shutil.which(name)
    if which_hit and "windowsapps" not in which_hit.lower():
        return Path(which_hit)

    exe_names = [f"{name}.exe", f"{name}.cmd", name] if os.name == "nt" else [name]
    for directory in [*extra_dirs, *get_registry_path_dirs()]:
        try:
            if not directory.is_dir():
                continue
            for exe in exe_names:
                cand = directory / exe
                if cand.is_file():
                    return cand
        except OSError:
            continue
    raise FileNotFoundError(f"Required executable '{name}' not found on PATH or standard tool dirs.")


def run_cmd(cmd: list[str], cwd: Path | None = None) -> subprocess.CompletedProcess:
    try:
        return subprocess.run(
            cmd,
            cwd=str(cwd) if cwd else None,
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
        )
    except PermissionError as exc:
        raise PermissionError(f"Access denied executing {cmd[0]}: {exc}") from exc


def verify_exports_and_deps(so_path: Path, llvm_bin: Path) -> None:
    nm_exe = llvm_bin / ("llvm-nm.exe" if os.name == "nt" else "llvm-nm")
    readelf_exe = llvm_bin / ("llvm-readelf.exe" if os.name == "nt" else "llvm-readelf")
    if not nm_exe.is_file():
        raise FileNotFoundError(f"llvm-nm not found at {nm_exe}")
    if not readelf_exe.is_file():
        raise FileNotFoundError(f"llvm-readelf not found at {readelf_exe}")

    nm_res = run_cmd([str(nm_exe), "-D", "--defined-only", str(so_path)])
    if nm_res.returncode != 0:
        raise RuntimeError(f"llvm-nm failed:\n{nm_res.stdout}\n{nm_res.stderr}")

    exported: dict[str, str] = {}
    for line in nm_res.stdout.splitlines():
        parts = line.strip().split()
        if len(parts) >= 3 and parts[-2].upper() != "U":
            exported[parts[-1]] = parts[-2]

    missing = [sym for sym in REQUIRED_EXPORTS if sym not in exported]
    if missing:
        raise RuntimeError(f"Missing required exported Vulkan/HAL symbols: {', '.join(missing)}")

    if exported.get("HMI") != "D":
        raise RuntimeError(
            f"Expected HMI to be writable data ('D'), got '{exported.get('HMI')}'"
        )

    non_text_vk = [sym for sym, typ in exported.items() if sym != "HMI" and typ not in ("T", "W")]
    if non_text_vk:
        raise RuntimeError(f"Expected text symbol type for Vulkan exports: {', '.join(non_text_vk)}")

    extra = [sym for sym in exported if sym not in REQUIRED_EXPORTS]
    print(f"[build-shim] Dynamic exports ({len(exported)}): {', '.join(f'{exported[s]}:{s}' for s in exported)}")
    if extra:
        raise RuntimeError(f"Unexpected extra exported symbols: {', '.join(extra)}")

    re_res = run_cmd([str(readelf_exe), "-d", str(so_path)])
    if re_res.returncode != 0:
        raise RuntimeError(f"llvm-readelf failed:\n{re_res.stdout}\n{re_res.stderr}")

    needed: list[str] = []
    for line in re_res.stdout.splitlines():
        if "(NEEDED)" in line:
            match = re.search(r"Shared library:\s*\[([^\]]+)\]", line)
            if match:
                needed.append(match.group(1))

    disallowed = [lib for lib in needed if lib not in ALLOWED_NEEDED_LIBS]
    print(f"[build-shim] DT_NEEDED ({len(needed)}): {', '.join(needed)}")
    if disallowed:
        raise RuntimeError(f"Disallowed DT_NEEDED dependencies: {', '.join(disallowed)}")

    # Verify 16 KB PT_LOAD ELF alignment for Android 15+/16+/17 compatibility.
    ok_16k, msg_16k, load_count = verify_elf64_arm64_so(so_path, require_16kb=True)
    if not ok_16k:
        raise RuntimeError(f"16 KB alignment check failed: {msg_16k}")
    print(f"[build-shim] 16 KB alignment: PASS ({load_count} PT_LOAD segments)")


def main() -> int:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    if hasattr(sys.stderr, "reconfigure"):
        sys.stderr.reconfigure(encoding="utf-8", errors="replace")

    parser = argparse.ArgumentParser(
        description="Compile, strip, and verify libvulkan_radv_fsr.so with Android NDK r29."
    )
    parser.add_argument("--clean", action="store_true", help="Remove build directory before configuring")
    parser.add_argument("--debug", action="store_true", help="Build Debug instead of Release")
    parser.add_argument("--skip-verify", action="store_true", help="Skip llvm-nm and llvm-readelf checks")
    parser.add_argument("--build-dir", type=Path, default=None, help="Out-of-tree CMake build directory")
    args = parser.parse_args()

    root = find_repo_root(Path(__file__))
    shim_src = root / "native" / "fsr1-shim"
    build_dir = (args.build_dir.resolve() if args.build_dir else root / "build" / "fsr1-shim")
    out_so = root / "prebuilt" / "arm64-v8a" / "libvulkan_radv_fsr.so"

    try:
        ndk = find_ndk()
        llvm_bin = find_host_llvm_bin(ndk)

        extra_dirs: list[Path] = []
        for sdk in sdk_roots():
            cmake_base = sdk / "cmake"
            try:
                if cmake_base.is_dir():
                    extra_dirs.extend(
                        sorted(
                            cmake_base.glob("*/bin"),
                            key=lambda p: tuple(int(x) for x in re.findall(r"\d+", p.parent.name)) or (0,),
                            reverse=True,
                        )
                    )
            except OSError:
                continue
        if os.name == "nt":
            extra_dirs.extend([
                Path(sys.executable).resolve().parent / "Scripts",
                Path("C:/Program Files/CMake/bin"),
            ])
        else:
            extra_dirs.extend([
                Path(sys.executable).resolve().parent,
                Path("/opt/homebrew/bin"),
                Path("/usr/local/bin"),
            ])

        cmake_exe = find_executable("cmake", extra_dirs)
        ninja_exe = find_executable("ninja", extra_dirs)
        strip_exe = llvm_bin / ("llvm-strip.exe" if os.name == "nt" else "llvm-strip")
        if not strip_exe.is_file():
            raise FileNotFoundError(f"llvm-strip not found at {strip_exe}")

        if args.clean and build_dir.exists():
            shutil.rmtree(build_dir)
        build_dir.mkdir(parents=True, exist_ok=True)

        build_type = "Debug" if args.debug else "Release"
        toolchain_file = ndk / "build" / "cmake" / "android.toolchain.cmake"

        print(f"[build-shim] NDK       : {ndk}")
        print(f"[build-shim] CMake     : {cmake_exe}")
        print(f"[build-shim] Ninja     : {ninja_exe}")
        print(f"[build-shim] Build Dir : {build_dir}")
        print(f"[build-shim] Type      : {build_type} (arm64-v8a / android-26 / c++_static)")

        cfg_cmd = [
            str(cmake_exe),
            "-S",
            str(shim_src),
            "-B",
            str(build_dir),
            "-G",
            "Ninja",
            f"-DCMAKE_TOOLCHAIN_FILE={toolchain_file}",
            "-DANDROID_ABI=arm64-v8a",
            "-DANDROID_PLATFORM=android-26",
            "-DANDROID_STL=c++_static",
            f"-DCMAKE_BUILD_TYPE={build_type}",
            f"-DCMAKE_MAKE_PROGRAM={ninja_exe}",
        ]
        cfg_res = run_cmd(cfg_cmd, cwd=root)
        if cfg_res.stdout.strip():
            print(cfg_res.stdout.strip())
        if cfg_res.stderr.strip():
            print(cfg_res.stderr.strip(), file=sys.stderr if cfg_res.returncode != 0 else sys.stdout)
        if cfg_res.returncode != 0:
            return cfg_res.returncode

        bld_cmd = [str(cmake_exe), "--build", str(build_dir), "--target", "vulkan_radv_fsr"]
        bld_res = run_cmd(bld_cmd, cwd=root)
        if bld_res.stdout.strip():
            print(bld_res.stdout.strip())
        if bld_res.stderr.strip():
            print(bld_res.stderr.strip(), file=sys.stderr if bld_res.returncode != 0 else sys.stdout)
        if bld_res.returncode != 0:
            return bld_res.returncode

        built_so = build_dir / "libvulkan_radv_fsr.so"
        if not built_so.is_file():
            raise FileNotFoundError(f"Expected built binary missing: {built_so}")

        out_so.parent.mkdir(parents=True, exist_ok=True)
        tmp_so = out_so.with_suffix(".so.tmp")
        try:
            if args.debug:
                shutil.copy2(built_so, tmp_so)
            else:
                strip_res = run_cmd([str(strip_exe), "--strip-unneeded", "-o", str(tmp_so), str(built_so)])
                if strip_res.returncode != 0:
                    raise RuntimeError(f"llvm-strip failed:\n{strip_res.stdout}\n{strip_res.stderr}")

            if not args.skip_verify:
                verify_exports_and_deps(tmp_so, llvm_bin)

            tmp_so.replace(out_so)
        finally:
            if tmp_so.exists():
                tmp_so.unlink(missing_ok=True)

        print(
            f"[build-shim] Staged {out_so.relative_to(root)} "
            f"({out_so.stat().st_size:,} bytes, unstripped {built_so.stat().st_size:,} bytes)"
        )

        print("[build-shim] PASS")
        return 0
    except PermissionError as exc:
        print(f"[build-shim] BLOCKED (PermissionError): {exc}", file=sys.stderr)
        return 2
    except Exception as exc:
        print(f"[build-shim] ERR: {exc}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    raise SystemExit(main())
