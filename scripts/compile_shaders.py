#!/usr/bin/env python3
"""Fetch AMD FSR 1 headers and compile GLSL 450 compute shaders to SPIR-V C++ headers."""

import argparse
import hashlib
import http.client
import json
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import urllib.error
import urllib.request
from pathlib import Path

sys.dont_write_bytecode = True

SHADERS = [
    ("fsr1_easu_fp16.comp", "kFsr1EasuFp16Spv"),
    ("fsr1_easu_fp32.comp", "kFsr1EasuFp32Spv"),
    ("fsr1_rcas_fp16.comp", "kFsr1RcasFp16Spv"),
    ("fsr1_rcas_fp32.comp", "kFsr1RcasFp32Spv"),
]

FFX_FILES = (
    ("ffx_a.h", "A_GPU"),
    ("ffx_fsr1.h", "FsrEasu"),
)


def find_repo_root(start: Path) -> Path:
    cur = start.resolve()
    for candidate in [cur, *cur.parents]:
        if (candidate / "android-app").is_dir() and (candidate / "native").is_dir():
            return candidate
    return Path(__file__).resolve().parent.parent


def resolve_ffx_ref(root: Path) -> str:
    lock_path = root / "UPSTREAM_LOCK.json"
    if lock_path.exists():
        try:
            data = json.loads(lock_path.read_text(encoding="utf-8"))
            sha = data.get("upstreams", {}).get("fidelityfx-fsr", {}).get("sha", "")
            if sha and sha != "-":
                return sha
        except (OSError, json.JSONDecodeError):
            pass
    return "a21ffb8f6c13233ba336352bdff293894c706575"


def fetch_ffx_headers(root: Path, ffx_dir: Path, timeout: int, force: bool = False) -> bool:
    ffx_dir.mkdir(parents=True, exist_ok=True)
    ref = resolve_ffx_ref(root)
    all_ok = True
    for filename, sentinel in FFX_FILES:
        dest = ffx_dir / filename
        if dest.exists() and not force:
            text = dest.read_text(encoding="utf-8", errors="replace")
            if sentinel in text and len(text) > 1000:
                print(f"[compile-shaders] FFX header present: {dest.relative_to(root)}")
                continue
        url = f"https://raw.githubusercontent.com/GPUOpen-Effects/FidelityFX-FSR/{ref}/ffx-fsr/{filename}"
        print(f"[compile-shaders] Downloading {filename} ({ref})...")
        try:
            req = urllib.request.Request(
                url, headers={"User-Agent": "radv-xclipse-shader-builder/1.0"}
            )
            with urllib.request.urlopen(req, timeout=timeout) as resp:
                raw = resp.read().decode("utf-8", errors="replace")
            if sentinel not in raw or len(raw) < 1000:
                print(f"[compile-shaders] ERR: unexpected content in {filename}", file=sys.stderr)
                all_ok = False
                continue
            with dest.open("w", encoding="utf-8", newline="\n") as fh:
                fh.write(raw)
            print(f"[compile-shaders] Saved {dest.relative_to(root)} ({len(raw)} chars)")
        except (
            urllib.error.URLError,
            urllib.error.HTTPError,
            http.client.HTTPException,
            TimeoutError,
            OSError,
        ) as exc:
            print(f"[compile-shaders] ERR: failed to download {url}: {exc}", file=sys.stderr)
            all_ok = False
    return all_ok


def find_vulkan_tool(tool_name: str) -> Path | None:
    exe_names = [f"{tool_name}.exe", tool_name] if os.name == "nt" else [tool_name]
    for name in exe_names:
        found = shutil.which(name)
        if found:
            return Path(found)

    sdk_env = os.environ.get("VULKAN_SDK", "").strip()
    if sdk_env:
        for sub in ("Bin", "bin"):
            for name in exe_names:
                cand = Path(sdk_env) / sub / name
                if cand.is_file():
                    return cand

    if os.name == "nt":
        sdk_root = Path(r"C:\VulkanSDK")
        try:
            if sdk_root.is_dir():
                versions = sorted(
                    (p for p in sdk_root.iterdir() if p.is_dir()),
                    key=lambda p: tuple(int(x) for x in re.findall(r"\d+", p.name)),
                    reverse=True,
                )
                for ver_dir in versions:
                    for name in exe_names:
                        cand = ver_dir / "Bin" / name
                        if cand.is_file():
                            return cand
        except OSError:
            pass
    return None


def compile_single_shader(
    glslang: Path,
    spirv_opt: Path | None,
    spirv_val: Path | None,
    shaders_dir: Path,
    shader_file: str,
    tmp_dir: Path,
) -> tuple[list[int], str, str]:
    src_path = shaders_dir / shader_file
    if not src_path.is_file():
        raise FileNotFoundError(f"Missing shader source: {src_path}")

    target_env = "vulkan1.1" if "fp16" in shader_file else "vulkan1.0"
    raw_spv = tmp_dir / f"{src_path.stem}.raw.spv"
    out_spv = tmp_dir / f"{src_path.stem}.spv"
    cmd = [
        str(glslang),
        "-V",
        "--target-env",
        target_env,
        f"-I{shaders_dir}",
        "-o",
        str(raw_spv),
        str(src_path),
    ]
    res = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace")
    if res.returncode != 0:
        msg = (res.stdout + "\n" + res.stderr).strip()
        raise RuntimeError(f"glslangValidator failed for {shader_file}:\n{msg}")

    if spirv_opt is not None:
        ores = subprocess.run(
            [str(spirv_opt), "-O", "--strip-debug", str(raw_spv), "-o", str(out_spv)],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
        )
        if ores.returncode != 0:
            omsg = (ores.stdout + "\n" + ores.stderr).strip()
            raise RuntimeError(f"spirv-opt failed for {shader_file}:\n{omsg}")
    else:
        out_spv.write_bytes(raw_spv.read_bytes())

    spv_bytes = out_spv.read_bytes()
    if len(spv_bytes) == 0 or len(spv_bytes) % 4 != 0:
        raise RuntimeError(f"Invalid SPIR-V byte length ({len(spv_bytes)}) for {shader_file}")

    magic = struct.unpack_from("<I", spv_bytes, 0)[0]
    if magic != 0x07230203:
        raise RuntimeError(f"Invalid SPIR-V magic 0x{magic:08x} for {shader_file}")

    val_status = "SKIP"
    if spirv_val is not None:
        vres = subprocess.run(
            [str(spirv_val), "--target-env", target_env, str(out_spv)],
            capture_output=True,
            text=True,
            encoding="utf-8",
            errors="replace",
        )
        if vres.returncode != 0:
            vmsg = (vres.stdout + "\n" + vres.stderr).strip()
            raise RuntimeError(f"spirv-val failed for {shader_file}:\n{vmsg}")
        val_status = "PASS"

    words = list(struct.unpack(f"<{len(spv_bytes) // 4}I", spv_bytes))
    digest = hashlib.sha256(spv_bytes).hexdigest()[:16]
    return words, digest, val_status


def format_word_array(symbol: str, words: list[int]) -> list[str]:
    lines = [f"static constexpr uint32_t {symbol}[] = {{"]
    for i in range(0, len(words), 8):
        chunk = ", ".join(f"0x{w:08x}u" for w in words[i : i + 8])
        comma = "," if i + 8 < len(words) else ""
        lines.append(f"    {chunk}{comma}")
    lines.append("};")
    lines.append(f"static constexpr std::size_t {symbol}SizeBytes = sizeof({symbol});")
    lines.append("")
    return lines


def render_header(compiled: list[tuple[str, str, list[int], str, str]]) -> str:
    lines = [
        "// Auto-generated by scripts/compile_shaders.py -- DO NOT EDIT MANUALLY.",
        "// Target: Vulkan 1.1 (FP16) / Vulkan 1.0 (FP32) SPIR-V (AMD FidelityFX FSR 1.0 EASU + RCAS)",
        "#pragma once",
        "",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace radv_fsr::shaders {",
        "",
        "static constexpr uint32_t kDescriptorSet = 0u;",
        "static constexpr uint32_t kBindingInputSampler = 0u;",
        "static constexpr uint32_t kBindingOutputImage = 1u;",
        "static constexpr uint32_t kPushConstantSizeBytes = 64u;",
        "static constexpr uint32_t kWorkgroupSizeX = 64u;",
        "static constexpr uint32_t kTileSize = 16u;",
        "",
    ]
    for shader_file, symbol, words, digest, _ in compiled:
        lines.append(f"// Source: native/shaders/{shader_file} ({len(words)} words, sha256={digest}...)")
        lines.extend(format_word_array(symbol, words))
    lines.append("}  // namespace radv_fsr::shaders")
    return "\n".join(lines) + "\n"


def main() -> int:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    if hasattr(sys.stderr, "reconfigure"):
        sys.stderr.reconfigure(encoding="utf-8", errors="replace")

    parser = argparse.ArgumentParser(
        description="Fetch AMD FSR 1 headers and compile compute shaders to SPIR-V C++ header."
    )
    parser.add_argument(
        "--fetch-ffx-only",
        action="store_true",
        help="Download ffx_a.h and ffx_fsr1.h into native/shaders/ffx/ and exit",
    )
    parser.add_argument(
        "--force-fetch",
        action="store_true",
        help="Re-download ffx_a.h and ffx_fsr1.h even if already present",
    )
    parser.add_argument(
        "--check",
        action="store_true",
        help="Verify generated fsr1_shaders_spv.h matches compiled shaders",
    )
    parser.add_argument(
        "--validate-only",
        action="store_true",
        help="Compile and validate shaders with spirv-val without comparing SSA IDs",
    )
    parser.add_argument(
        "--allow-unoptimized",
        action="store_true",
        help="Allow skipping spirv-opt / spirv-val if absent on host",
    )
    parser.add_argument("--timeout", type=int, default=20, help="HTTP timeout (sec)")
    args = parser.parse_args()

    root = find_repo_root(Path(__file__))
    shaders_dir = root / "native" / "shaders"
    ffx_dir = shaders_dir / "ffx"
    out_header = root / "native" / "fsr1-shim" / "generated" / "fsr1_shaders_spv.h"

    if args.fetch_ffx_only:
        ok = fetch_ffx_headers(root, ffx_dir, args.timeout, force=args.force_fetch)
        return 0 if ok else 1

    if args.force_fetch or not (ffx_dir / "ffx_a.h").is_file() or not (ffx_dir / "ffx_fsr1.h").is_file():
        print("[compile-shaders] Fetching FFX headers..." if args.force_fetch else "[compile-shaders] Missing FFX headers; attempting fetch...")
        if not fetch_ffx_headers(root, ffx_dir, args.timeout, force=args.force_fetch):
            return 1

    glslang = find_vulkan_tool("glslangValidator")
    if glslang is None:
        print("[compile-shaders] ERR: glslangValidator not found in PATH or VULKAN_SDK.", file=sys.stderr)
        return 1
    spirv_opt = find_vulkan_tool("spirv-opt")
    spirv_val = find_vulkan_tool("spirv-val")
    if not args.allow_unoptimized and (spirv_opt is None or spirv_val is None):
        print(
            "[compile-shaders] ERR: spirv-opt and spirv-val are required (pass --allow-unoptimized to bypass).",
            file=sys.stderr,
        )
        return 1

    compiled: list[tuple[str, str, list[int], str, str]] = []
    try:
        with tempfile.TemporaryDirectory(prefix="fsr1_spv_") as tmp:
            tmp_dir = Path(tmp)
            for shader_file, symbol in SHADERS:
                words, digest, val_status = compile_single_shader(
                    glslang, spirv_opt, spirv_val, shaders_dir, shader_file, tmp_dir
                )
                compiled.append((shader_file, symbol, words, digest, val_status))
    except (RuntimeError, FileNotFoundError, OSError) as exc:
        print(f"[compile-shaders] ERR: {exc}", file=sys.stderr)
        return 1

    header_text = render_header(compiled)

    print(f"[compile-shaders] glslangValidator: {glslang}")
    print(f"[compile-shaders] spirv-opt: {spirv_opt if spirv_opt else 'not found (skipped)'}")
    print(f"[compile-shaders] spirv-val: {spirv_val if spirv_val else 'not found (skipped)'}")
    print("| Shader | Symbol | Words | Bytes | SHA-256 | spirv-val |")
    print("| :--- | :--- | ---: | ---: | :--- | :--- |")
    for shader_file, symbol, words, digest, val_status in compiled:
        print(
            f"| {shader_file} | {symbol} | {len(words)} | {len(words) * 4} | {digest} | {val_status} |"
        )

    if args.validate_only:
        if not out_header.is_file():
            print(f"[compile-shaders] ERR: missing {out_header.relative_to(root)}", file=sys.stderr)
            return 1
        existing_header = out_header.read_text(encoding="utf-8")
        missing_syms = [sym for _, sym, _, _, _ in compiled if sym not in existing_header]
        if missing_syms:
            print(
                f"[compile-shaders] ERR: {out_header.relative_to(root)} missing symbol(s): {', '.join(missing_syms)}",
                file=sys.stderr,
            )
            return 1
        print("[compile-shaders] VALIDATE PASS: all shaders compiled, validated, and present in header.")
        return 0

    if args.check:
        if not out_header.is_file():
            print(f"[compile-shaders] ERR: missing {out_header.relative_to(root)}", file=sys.stderr)
            return 1
        existing = out_header.read_text(encoding="utf-8")
        if existing != header_text:
            print(
                f"[compile-shaders] ERR: {out_header.relative_to(root)} is out of date.",
                file=sys.stderr,
            )
            return 1
        print(f"[compile-shaders] CHECK PASS: {out_header.relative_to(root)} is up to date.")
        return 0

    out_header.parent.mkdir(parents=True, exist_ok=True)
    with out_header.open("w", encoding="utf-8", newline="\n") as fh:
        fh.write(header_text)
    print(f"[compile-shaders] Generated {out_header.relative_to(root)}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
