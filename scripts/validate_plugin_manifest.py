#!/usr/bin/env python3
"""Validate RendererPlugin-v2 Gradle DSL, dual AndroidManifest metadata, and jniLibs."""

import argparse
import hashlib
import re
import struct
import sys
import xml.etree.ElementTree as ET
import zipfile
from pathlib import Path

sys.dont_write_bytecode = True

ANDROID_NS = "{http://schemas.android.com/apk/res/android}"
EXPECTED_SOS = ["libvulkan_radv_fsr.so", "libvulkan_radeon.so"]
EXPECTED_APK_SOS = [
    "lib/arm64-v8a/libvulkan_radv_fsr.so",
    "lib/arm64-v8a/libvulkan_radeon.so",
    "lib/arm64-v8a/libgpu_probe.so",
    "lib/arm64-v8a/libhardware.so",
]
PAGE_SIZE_16K = 0x4000
FORBIDDEN_DSL_RE = re.compile(r"\b(?:selectable|customizable|toggleable)\s*\(")


KNOWN_LAUNCHER_PACKAGES = {
    "com.tungsten.fcl",
    "com.movtery.zalithlauncher",
    "com.movtery.zalithlauncher.v2",
}


def strip_gradle_comments(text: str) -> str:
    # Remove block comments and line comments while preserving string literals (e.g. URLs).
    pattern = re.compile(r'("(?:\\.|[^"\\])*"|\'(?:\\.|[^\'\\])*\'|/\*.*?\*/|//[^\n]*)', re.DOTALL)
    return pattern.sub(lambda m: m.group(0) if m.group(0).startswith(('"', "'")) else "", text)


def find_repo_root(start: Path) -> Path:
    cur = start.resolve()
    for candidate in [cur, *cur.parents]:
        if (candidate / "android-app").is_dir() and (candidate / "native").is_dir():
            return candidate
    return Path(__file__).resolve().parent.parent


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 256), b""):
            h.update(chunk)
    return h.hexdigest()


def verify_zip_entry_16kb_aligned(zf: zipfile.ZipFile, info: zipfile.ZipInfo) -> tuple[bool, str]:
    if info.compress_type != zipfile.ZIP_STORED:
        return True, "compressed"
    with open(zf.filename, "rb") as raw:
        raw.seek(info.header_offset + 26)
        name_len, extra_len = struct.unpack("<HH", raw.read(4))
        data_offset = info.header_offset + 30 + name_len + extra_len
    if data_offset % PAGE_SIZE_16K != 0:
        return False, f"uncompressed zip data offset 0x{data_offset:x} not 16 KB aligned"
    return True, "OK"


def main() -> int:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    if hasattr(sys.stderr, "reconfigure"):
        sys.stderr.reconfigure(encoding="utf-8", errors="replace")

    parser = argparse.ArgumentParser(
        description="Validate android-app RendererPlugin-v2 config and jniLibs."
    )
    parser.add_argument("--app-dir", type=Path, default=None, help="Path to android-app/")
    parser.add_argument(
        "--prebuilt-dir",
        type=Path,
        default=None,
        help="Path to prebuilt/arm64-v8a/ (defaults to <app-dir>/../prebuilt/arm64-v8a)",
    )
    parser.add_argument("--apk", type=Path, default=None, help="Optional APK path to check 16 KB ELF alignment")
    parser.add_argument(
        "--strict", action="store_true", help="Exit 1 on missing/invalid config"
    )
    args = parser.parse_args()

    root = find_repo_root(Path(__file__))
    scripts_dir = str(root / "scripts")
    if scripts_dir not in sys.path:
        sys.path.insert(0, scripts_dir)
    from elf_utils import verify_elf64_arm64_so, verify_elf64_arm64_stream

    app_dir = args.app_dir.resolve() if args.app_dir else (root / "android-app")

    if not app_dir.exists() or not any(app_dir.iterdir()):
        print(f"[validate-plugin] NOT_INITIALIZED: {app_dir} is empty or missing.")
        return 1 if args.strict else 0

    issues: list[str] = []

    def non_build(paths: list[Path]) -> list[Path]:
        return [
            p for p in paths
            if "build" not in p.relative_to(app_dir).parts
            and ".gradle" not in p.relative_to(app_dir).parts
        ]

    gradle_files = non_build(list(app_dir.rglob("build.gradle.kts"))) + non_build(
        list(app_dir.rglob("build.gradle"))
    )
    gradle_text = strip_gradle_comments(
        "\n".join(g.read_text(encoding="utf-8", errors="replace") for g in gradle_files)
    )
    if "RendererPlugin-v2" not in gradle_text:
        issues.append("Gradle dependency ZalithLauncher.RendererPlugin-v2:dsl:1.0.1 missing")
    if not re.search(r"\bresValues\s*=\s*true\b", gradle_text):
        issues.append("buildFeatures { resValues = true } not detected in Gradle scripts")
    if not re.search(r"\buseLegacyPackaging\s*=\s*true\b", gradle_text):
        issues.append("packaging { jniLibs { useLegacyPackaging = true } } not detected in Gradle scripts")
    for m in FORBIDDEN_DSL_RE.finditer(gradle_text):
        issues.append(f"Deprecated interactive Launcher DSL option found (app-only config required): {m.group(0)}")

    manifests = non_build(list(app_dir.rglob("AndroidManifest.xml")))
    if not manifests:
        issues.append("AndroidManifest.xml not found under android-app/")
    else:
        has_v1 = False
        has_v2 = False
        has_zalith_renderer = False
        has_driver_lib = False
        has_queries = False
        for mf in manifests:
            try:
                tree = ET.parse(mf)
            except ET.ParseError as exc:
                issues.append(f"Invalid XML in {mf}: {exc}")
                continue
            for meta in tree.iter("meta-data"):
                name = meta.attrib.get(f"{ANDROID_NS}name", "")
                val = meta.attrib.get(f"{ANDROID_NS}value", "")
                res = meta.attrib.get(f"{ANDROID_NS}resource", "")
                if name == "fclPlugin" and val.lower() == "true":
                    has_v1 = True
                if name == "fclPlugin_V2":
                    if res == "@string/config":
                        has_v2 = True
                    else:
                        issues.append(
                            'AndroidManifest fclPlugin_V2 must use android:resource="@string/config"'
                        )
                if name.startswith("title_"):
                    issues.append(f"Deprecated Launcher option metadata found in manifest: {name}")
                if name == "zalithRendererPlugin" and val.lower() == "true":
                    has_zalith_renderer = True
                if name == "driver_lib" and val == "libvulkan_radv_fsr.so":
                    has_driver_lib = True
            for q in tree.iter("queries"):
                for el in q.iter("package"):
                    pkg_name = el.attrib.get(f"{ANDROID_NS}name", "")
                    if pkg_name in KNOWN_LAUNCHER_PACKAGES:
                        has_queries = True
        if not has_v1:
            issues.append("AndroidManifest missing <meta-data android:name=\"fclPlugin\" android:value=\"true\" />")
        if not has_v2:
            issues.append("AndroidManifest missing <meta-data android:name=\"fclPlugin_V2\" android:resource=\"@string/config\" />")
        if not has_zalith_renderer:
            issues.append("AndroidManifest missing <meta-data android:name=\"zalithRendererPlugin\" android:value=\"true\" />")
        if not has_driver_lib:
            issues.append("AndroidManifest missing <meta-data android:name=\"driver_lib\" android:value=\"libvulkan_radv_fsr.so\" />")
        if not has_queries:
            issues.append("AndroidManifest missing <queries> with FCL / Zalith Launcher <package> entries")

    prebuilt_dir = (
        args.prebuilt_dir.resolve()
        if args.prebuilt_dir
        else (app_dir.parent / "prebuilt" / "arm64-v8a")
    )
    prebuilt_zink_dir = prebuilt_dir / "zink"
    jni_dirs = non_build(list(app_dir.rglob("jniLibs/arm64-v8a")))
    found_sos: set[str] = set()
    for jdir in jni_dirs:
        if jdir.is_dir():
            for f in sorted(jdir.glob("*.so")):
                found_sos.add(f.name)
                ok_16k, reason, _ = verify_elf64_arm64_so(f, require_16kb=True)
                if not ok_16k:
                    issues.append(f"jniLibs/arm64-v8a/{f.name} is not 16 KB aligned: {reason}")
                pb = prebuilt_dir / f.name
                pb_zink = prebuilt_zink_dir / f.name
                expected_pb = pb if pb.is_file() else (pb_zink if pb_zink.is_file() else None)
                if expected_pb is not None and sha256_file(expected_pb) != sha256_file(f):
                    issues.append(
                        f"jniLibs/arm64-v8a/{f.name} SHA-256 differs from {expected_pb} (rebuild Gradle to re-stage)"
                    )
    for req_so in EXPECTED_SOS:
        if req_so not in found_sos:
            issues.append(f"Missing staged native library in jniLibs/arm64-v8a/: {req_so}")

    if args.apk is not None:
        apk_path = args.apk.resolve()
        if not apk_path.is_file():
            issues.append(f"APK not found for 16 KB check: {apk_path}")
        else:
            try:
                with zipfile.ZipFile(apk_path, "r") as zf:
                    apk_sos = [info for info in zf.infolist() if info.filename.endswith(".so")]
                    apk_so_names = {info.filename for info in apk_sos}
                    if not apk_sos:
                        issues.append(f"No .so files found in APK: {apk_path}")
                    for req in EXPECTED_APK_SOS:
                        if req not in apk_so_names:
                            issues.append(f"APK missing required native library: {req}")
                    for info in apk_sos:
                        if not info.filename.startswith("lib/arm64-v8a/"):
                            issues.append(f"Unexpected foreign-ABI native library in APK: {info.filename}")
                            continue
                        with zf.open(info, "r") as entry_fh:
                            ok_16k, reason, _ = verify_elf64_arm64_stream(
                                entry_fh, info.file_size, require_16kb=True
                            )
                        if not ok_16k:
                            issues.append(f"APK entry {info.filename} is not 16 KB aligned: {reason}")
                        ok_zip, zip_reason = verify_zip_entry_16kb_aligned(zf, info)
                        if not ok_zip:
                            issues.append(f"APK entry {info.filename}: {zip_reason}")
            except (zipfile.BadZipFile, struct.error, OSError) as exc:
                issues.append(f"Failed to inspect APK {apk_path.name}: {exc}")

    if issues:
        print(f"[validate-plugin] FOUND {len(issues)} issue(s):")
        for item in issues:
            print(f"  - {item}")
        return 1 if args.strict else 0

    print("[validate-plugin] PASS: Gradle DSL, dual manifest metadata, and jniLibs verified.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
