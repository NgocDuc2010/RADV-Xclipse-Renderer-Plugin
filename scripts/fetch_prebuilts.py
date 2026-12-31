#!/usr/bin/env python3
"""Fetch, extract, and ELF-verify arm64-v8a RADV + Mesa Zink prebuilts on Windows/Linux."""

import argparse
import fnmatch
import hashlib
import http.client
import json
import os
import shutil
import sys
import tarfile
import tempfile
import urllib.error
import urllib.parse
import urllib.request
import zipfile
from pathlib import Path

sys.dont_write_bytecode = True

_SCRIPTS_DIR = str(Path(__file__).resolve().parent)
if _SCRIPTS_DIR not in sys.path:
    sys.path.insert(0, _SCRIPTS_DIR)

from elf_utils import verify_elf64_arm64_so

RADV_EXCLUDE_TOKENS = (
    "glibc",
    "wayland",
    "proot",
    "termux",
    "x86",
    "armeabi",
    "arm32",
    "source",
    "src",
    "debug",
    ".sha256",
    ".sha512",
    ".txt",
    ".json",
    ".md",
)

ZINK_ALLOW_PATTERNS = (
    "libosmesa*.so*",
    "libegl*.so*",
    "libgl*.so*",
    "libgles*.so*",
    "libglapi*.so*",
    "libgallium*.so*",
    "libzink*.so*",
    "zink_dri.so",
    "libdri*.so*",
    "libdrm*.so*",
    "libexpat*.so*",
    "libz*.so*",
    "libc++_shared.so",
    "libxshmfence*.so*",
    "libglx*.so*",
    "libmesa*.so*",
)

ZINK_EXCLUDE_TOKENS = (
    "freedreno",
    "turnip",
    "panfrost",
    "lavapipe",
    "lvp",
    "radeon",
    "swrast",
    "softpipe",
    "nouveau",
    "vulkan.",
    "libvulkan_",
)


def find_repo_root(start: Path) -> Path:
    cur = start.resolve()
    for candidate in [cur, *cur.parents]:
        if (candidate / "android-app").is_dir() and (candidate / "native").is_dir():
            return candidate
    return Path(__file__).resolve().parent.parent


def gh_headers(accept: str = "application/vnd.github+json") -> dict[str, str]:
    headers = {
        "User-Agent": "radv-xclipse-renderer-plugin-fetcher/1.0",
        "Accept": accept,
    }
    token = os.environ.get("GITHUB_TOKEN", "").strip()
    if token:
        headers["Authorization"] = f"Bearer {token}"
    return headers


def fetch_json(url: str, timeout: int) -> object:
    req = urllib.request.Request(url, headers=gh_headers())
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return json.loads(resp.read().decode("utf-8", errors="replace"))


def download_file(url: str, dest: Path, timeout: int) -> None:
    # Avoid forwarding GitHub Authorization header to public browser_download_url redirects.
    headers = {
        "User-Agent": "radv-xclipse-renderer-plugin-fetcher/1.0",
        "Accept": "application/octet-stream",
    }
    req = urllib.request.Request(url, headers=headers)
    with urllib.request.urlopen(req, timeout=timeout) as resp, dest.open("wb") as out:
        shutil.copyfileobj(resp, out, length=1024 * 256)


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 256), b""):
            h.update(chunk)
    return h.hexdigest()


def verify_elf_aarch64(path: Path) -> tuple[bool, str]:
    ok, msg, load_count = verify_elf64_arm64_so(path, require_16kb=True)
    if not ok:
        return False, msg
    return True, f"ELF64 LSB ET_DYN EM_AARCH64 16KB ({load_count} PT_LOAD)"


def is_archive(path: Path) -> bool:
    name = path.name.lower()
    return name.endswith((".zip", ".apk", ".tar.gz", ".tgz", ".tar.xz", ".tar.bz2", ".tar"))


def extract_archive(archive_path: Path, dest_dir: Path) -> list[Path]:
    name = archive_path.name.lower()
    extracted: list[Path] = []
    if name.endswith((".zip", ".apk")):
        with zipfile.ZipFile(archive_path, "r") as zf:
            for member in zf.infolist():
                if member.is_dir():
                    continue
                rel = Path(member.filename)
                if rel.is_absolute() or ".." in rel.parts:
                    continue
                target = (dest_dir / rel).resolve()
                if not target.is_relative_to(dest_dir.resolve()):
                    continue
                target.parent.mkdir(parents=True, exist_ok=True)
                with zf.open(member, "r") as src, target.open("wb") as out:
                    shutil.copyfileobj(src, out)
                extracted.append(target)
        return extracted

    if name.endswith((".tar.gz", ".tgz", ".tar.xz", ".tar.bz2", ".tar")):
        with tarfile.open(archive_path, "r:*") as tf:
            for member in tf.getmembers():
                if not member.isfile():
                    continue
                rel = Path(member.name)
                if rel.is_absolute() or ".." in rel.parts:
                    continue
                target = (dest_dir / rel).resolve()
                if not target.is_relative_to(dest_dir.resolve()):
                    continue
                target.parent.mkdir(parents=True, exist_ok=True)
                src = tf.extractfile(member)
                if src is None:
                    continue
                with src, target.open("wb") as out:
                    shutil.copyfileobj(src, out)
                extracted.append(target)
        return extracted

    raise ValueError(f"Unsupported archive format: {archive_path.name}")


def score_radv_asset(name: str) -> int:
    low = name.lower()
    if any(tok in low for tok in RADV_EXCLUDE_TOKENS):
        return -1000
    if not (low.endswith((".zip", ".apk", ".so", ".tar.gz", ".tgz", ".tar.xz"))):
        return -500
    score = 0
    if "radv" in low:
        score += 30
    if "xclipse" in low:
        score += 20
    if "android" in low or "bionic" in low or "adrenotools" in low:
        score += 40
    if "arm64" in low or "aarch64" in low:
        score += 20
    if "pgo" in low or "lto" in low:
        score += 10
    if low.endswith(".zip"):
        score += 15
    elif low.endswith(".so"):
        score += 10
    return score


def score_zink_asset(name: str) -> int:
    low = name.lower()
    if any(tok in low for tok in ("armeabi", "arm32", "x86", "source", "src", ".sha256", ".txt", ".json", ".md")):
        return -1000
    if not low.endswith((".apk", ".zip", ".tar.gz", ".tgz", ".tar.xz")):
        return -500
    score = 0
    if "arm64" in low or "aarch64" in low or "v8a" in low:
        score += 40
    if "zink" in low:
        score += 35
    if "mesa" in low:
        score += 25
    if low.endswith(".apk"):
        score += 20
    elif low.endswith(".zip"):
        score += 15
    return score


def select_release_asset(repo: str, timeout: int, scorer, tag_override: str | None = None) -> tuple[str, str, str] | None:
    base = f"https://api.github.com/repos/{repo}/releases"
    releases: list[dict] = []
    if tag_override:
        tagged = fetch_json(f"{base}/tags/{urllib.parse.quote(tag_override, safe='')}", timeout)
        if isinstance(tagged, dict):
            releases.append(tagged)
    else:
        try:
            latest = fetch_json(f"{base}/latest", timeout)
            if isinstance(latest, dict):
                releases.append(latest)
        except urllib.error.HTTPError as exc:
            if exc.code != 404:
                raise

    def _pick(rel_list: list[dict]) -> tuple[str, str, str] | None:
        for rel in rel_list:
            tag = rel.get("tag_name") or "-"
            assets = rel.get("assets") or []
            ranked: list[tuple[int, dict]] = []
            for asset in assets:
                name = asset.get("name") or ""
                s = scorer(name)
                if s > -100:
                    ranked.append((s, asset))
            if ranked:
                ranked.sort(key=lambda pair: pair[0], reverse=True)
                best = ranked[0][1]
                url = best.get("browser_download_url") or ""
                if url:
                    return tag, best.get("name", ""), url
        return None

    picked = _pick(releases)
    if picked is not None:
        return picked

    if tag_override:
        return None
    try:
        listed = fetch_json(f"{base}?per_page=10", timeout)
        if isinstance(listed, list):
            extra = [r for r in listed if isinstance(r, dict) and r not in releases]
            return _pick(extra)
    except urllib.error.HTTPError as exc:
        if exc.code != 404:
            raise
    return None


def rank_radv_sos(files: list[Path], base_dir: Path | None = None) -> list[Path]:
    candidates: list[tuple[int, Path]] = []
    for p in files:
        if not p.is_file():
            continue
        rel = p.relative_to(base_dir).as_posix() if base_dir is not None else p.name
        low_path = rel.lower()
        low_name = p.name.lower()
        if any(bad in low_path for bad in ("armeabi", "x86", "x86_64")):
            continue
        if ".so" not in low_name:
            continue
        score = 0
        if low_name == "libvulkan_radeon.so":
            score += 100
        elif low_name == "vulkan.radeon.so":
            score += 90
        elif "radeon" in low_name:
            score += 60
        elif "vulkan" in low_name:
            score += 30
        if "arm64-v8a" in low_path or "aarch64" in low_path:
            score += 25
        if score > 0:
            candidates.append((score, p))
    candidates.sort(key=lambda item: item[0], reverse=True)
    return [p for _, p in candidates]


def stage_radv_from_path(source_path: Path, output_path: Path) -> tuple[bool, str]:
    with tempfile.TemporaryDirectory(prefix="radv_stage_") as tmp_dir:
        tmp_root = Path(tmp_dir)
        if is_archive(source_path):
            extracted = extract_archive(source_path, tmp_root)
            candidates = rank_radv_sos(extracted, base_dir=tmp_root)
            if not candidates:
                return False, f"no libvulkan_radeon.so / vulkan.radeon.so found inside {source_path.name}"
        elif source_path.suffix.lower() == ".so" or ".so." in source_path.name.lower():
            candidates = [source_path]
        else:
            return False, f"unrecognized RADV file type: {source_path.name}"

        picked: Path | None = None
        last_err = "no valid ELF candidate"
        for cand in candidates:
            ok, msg = verify_elf_aarch64(cand)
            if ok:
                picked = cand
                break
            last_err = f"ELF validation failed for {cand.name}: {msg}"
        if picked is None:
            return False, last_err

        output_path.parent.mkdir(parents=True, exist_ok=True)
        tmp_out = output_path.with_name(f".{output_path.name}.tmp")
        try:
            shutil.copy2(picked, tmp_out)
            ok_out, msg_out = verify_elf_aarch64(tmp_out)
            if not ok_out:
                tmp_out.unlink(missing_ok=True)
                return False, f"post-copy ELF check failed: {msg_out}"
            tmp_out.replace(output_path)
        finally:
            tmp_out.unlink(missing_ok=True)
        size_kb = output_path.stat().st_size / 1024.0
        digest = sha256_file(output_path)
        return True, f"{msg_out} | {size_kb:.1f} KB | sha256={digest[:16]}..."


def is_allowed_zink_so(path: Path, base_dir: Path | None = None) -> bool:
    rel = path.relative_to(base_dir).as_posix() if base_dir is not None else path.name
    low_path = rel.lower()
    low_name = path.name.lower()
    if not low_name.endswith(".so"):
        return False
    if any(bad in low_path for bad in ("armeabi", "x86", "x86_64")):
        return False
    if any(excl in low_name for excl in ZINK_EXCLUDE_TOKENS):
        return False
    return any(fnmatch.fnmatch(low_name, pat) for pat in ZINK_ALLOW_PATTERNS)


def stage_zink_from_path(source_path: Path, zink_dir: Path) -> tuple[bool, list[str], str]:
    staged: list[str] = []
    with tempfile.TemporaryDirectory(prefix="zink_stage_") as tmp_dir:
        tmp_root = Path(tmp_dir)
        candidates: list[Path]
        rel_base: Path | None
        if is_archive(source_path):
            candidates = extract_archive(source_path, tmp_root)
            rel_base = tmp_root
        elif ".so" in source_path.name.lower():
            candidates = [source_path]
            rel_base = None
        else:
            return False, staged, f"unrecognized Zink file type: {source_path.name}"

        matched = [p for p in candidates if p.is_file() and is_allowed_zink_so(p, base_dir=rel_base)]
        if not matched:
            return False, staged, f"no arm64-v8a Mesa Zink .so files matched in {source_path.name}"

        valid_by_name: dict[str, tuple[Path, str]] = {}
        rejected: list[str] = []
        for src in matched:
            ok, msg = verify_elf_aarch64(src)
            if not ok:
                rejected.append(f"{src.name}: {msg}")
                continue
            prev = valid_by_name.get(src.name)
            src_norm = (src.relative_to(rel_base).as_posix() if rel_base else src.name).lower()
            is_arm64_path = ("arm64-v8a" in src_norm) or ("aarch64" in src_norm)
            if prev is None:
                valid_by_name[src.name] = (src, msg)
            else:
                prev_norm = (prev[0].relative_to(rel_base).as_posix() if rel_base else prev[0].name).lower()
                prev_arm64_path = ("arm64-v8a" in prev_norm) or ("aarch64" in prev_norm)
                if is_arm64_path and not prev_arm64_path:
                    valid_by_name[src.name] = (src, msg)

        if not valid_by_name:
            detail = "; ".join(rejected[:5]) if rejected else "no valid candidates"
            return False, staged, f"all matched Zink .so candidates failed validation ({detail})"

        zink_dir.mkdir(parents=True, exist_ok=True)
        for old_so in zink_dir.glob("*.so*"):
            old_so.unlink(missing_ok=True)
        for _, (src, msg) in sorted(valid_by_name.items()):
            dest = zink_dir / src.name
            tmp_dest = dest.with_name(f".{dest.name}.tmp")
            try:
                shutil.copy2(src, tmp_dest)
                tmp_dest.replace(dest)
            finally:
                tmp_dest.unlink(missing_ok=True)
            staged.append(f"{src.name} ({msg}, {dest.stat().st_size / 1024.0:.1f} KB)")

    return True, staged, f"staged {len(staged)} ELF64 AArch64 library(ies)"


def print_manual_instructions(
    radv_url: str | None,
    zink_url: str | None,
    radv_repo: str = "JimVulkan/radv-xclipse",
    zink_repo: str = "Vera-Firefly/FCL-Mesa-Plugin",
) -> None:
    radv_page = radv_url or f"https://github.com/{radv_repo}/releases/latest"
    zink_page = zink_url or f"https://github.com/{zink_repo}/releases/latest"
    print("\n[fetch-prebuilts] Manual download fallback:")
    print(f"  1. RADV-Xclipse Releases: {radv_page}")
    print("     -> Run: python scripts/fetch_prebuilts.py --radv-only --local-radv <downloaded_zip_or_so>")
    print(f"  2. Mesa Zink (FCL/ZL) Releases: {zink_page}")
    print("     -> Run: python scripts/fetch_prebuilts.py --zink-only --local-zink <downloaded_apk_or_zip>")


def main() -> int:
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    if hasattr(sys.stderr, "reconfigure"):
        sys.stderr.reconfigure(encoding="utf-8", errors="replace")

    parser = argparse.ArgumentParser(
        description="Fetch and verify arm64-v8a libvulkan_radeon.so + Mesa Zink prebuilts."
    )
    parser.add_argument("--radv-only", action="store_true", help="Only fetch/stage RADV")
    parser.add_argument("--zink-only", action="store_true", help="Only fetch/stage Mesa Zink")
    parser.add_argument("--skip-zink", action="store_true", help="Skip Mesa Zink download")
    parser.add_argument("--radv-repo", default="JimVulkan/radv-xclipse", help="GitHub owner/repo for RADV")
    parser.add_argument("--radv-tag", default=None, help="Optional release tag override for RADV")
    parser.add_argument("--locked", action="store_true", help="Pin RADV release tag from UPSTREAM_LOCK.json")
    parser.add_argument("--zink-repo", default="Vera-Firefly/FCL-Mesa-Plugin", help="GitHub owner/repo for Zink")
    parser.add_argument("--local-radv", type=Path, default=None, help="Stage RADV from local .so/.zip/.tar.*")
    parser.add_argument("--local-zink", type=Path, default=None, help="Stage Zink from local .apk/.zip/.tar.*")
    parser.add_argument("--timeout", type=int, default=30, help="HTTP timeout in seconds")
    args = parser.parse_args()

    if args.radv_only and args.zink_only:
        print("[fetch-prebuilts] ERR: --radv-only and --zink-only are mutually exclusive.", file=sys.stderr)
        return 2

    root = find_repo_root(Path(__file__))
    prebuilt_dir = root / "prebuilt" / "arm64-v8a"
    radv_out = prebuilt_dir / "libvulkan_radeon.so"
    zink_dir = prebuilt_dir / "zink"

    want_radv = not args.zink_only
    want_zink = not args.radv_only and not args.skip_zink

    radv_ok = True
    zink_ok = True
    radv_manual_url: str | None = None
    zink_manual_url: str | None = None

    if want_radv:
        radv_ok = False
        if args.local_radv is not None:
            src = args.local_radv.resolve()
            if not src.exists():
                print(f"[fetch-prebuilts] ERR: local RADV path not found: {src}", file=sys.stderr)
            else:
                try:
                    radv_ok, detail = stage_radv_from_path(src, radv_out)
                    tag = "PASS" if radv_ok else "ERR"
                    print(f"[fetch-prebuilts] RADV (local): {tag} -> {detail}")
                except (zipfile.BadZipFile, tarfile.TarError, OSError, ValueError) as exc:
                    print(f"[fetch-prebuilts] ERR: local RADV failed: {exc}", file=sys.stderr)
        else:
            try:
                radv_tag = args.radv_tag
                if not radv_tag and args.locked:
                    lock_file = root / "UPSTREAM_LOCK.json"
                    if lock_file.is_file():
                        lock_data = json.loads(lock_file.read_text(encoding="utf-8"))
                        radv_tag = lock_data.get("upstreams", {}).get("radv-xclipse", {}).get("tag") or None
                picked = select_release_asset(args.radv_repo, args.timeout, score_radv_asset, tag_override=radv_tag)
                if not picked:
                    print(f"[fetch-prebuilts] ERR: No Android arm64-v8a release asset found in {args.radv_repo}.")
                else:
                    tag, asset_name, dl_url = picked
                    safe_name = Path(asset_name).name or "radv_asset.zip"
                    radv_manual_url = dl_url
                    print(f"[fetch-prebuilts] Downloading RADV {tag}: {safe_name}")
                    with tempfile.TemporaryDirectory(prefix="radv_dl_") as tmp_dir:
                        dl_path = Path(tmp_dir) / safe_name
                        download_file(dl_url, dl_path, args.timeout)
                        radv_ok, detail = stage_radv_from_path(dl_path, radv_out)
                        status = "PASS" if radv_ok else "ERR"
                        print(f"[fetch-prebuilts] RADV ({tag}): {status} -> {detail}")
            except (
                urllib.error.URLError,
                urllib.error.HTTPError,
                http.client.HTTPException,
                zipfile.BadZipFile,
                tarfile.TarError,
                TimeoutError,
                OSError,
                ValueError,
            ) as exc:
                print(f"[fetch-prebuilts] ERR: RADV download failed: {exc}", file=sys.stderr)

    if want_zink:
        zink_ok = False
        if args.local_zink is not None:
            src = args.local_zink.resolve()
            if not src.exists():
                print(f"[fetch-prebuilts] WARN: local Zink path not found: {src}", file=sys.stderr)
            else:
                try:
                    zink_ok, items, detail = stage_zink_from_path(src, zink_dir)
                    tag = "PASS" if zink_ok else "WARN"
                    print(f"[fetch-prebuilts] Zink (local): {tag} -> {detail}")
                    for item in items:
                        print(f"  - {item}")
                except (zipfile.BadZipFile, tarfile.TarError, OSError, ValueError) as exc:
                    print(f"[fetch-prebuilts] WARN: local Zink failed: {exc}", file=sys.stderr)
        else:
            try:
                picked = select_release_asset(args.zink_repo, args.timeout, score_zink_asset)
                if not picked:
                    print(f"[fetch-prebuilts] WARN: No arm64-v8a Zink asset found in {args.zink_repo}.")
                else:
                    tag, asset_name, dl_url = picked
                    safe_name = Path(asset_name).name or "zink_asset.apk"
                    zink_manual_url = dl_url
                    print(f"[fetch-prebuilts] Downloading Zink {tag}: {safe_name}")
                    with tempfile.TemporaryDirectory(prefix="zink_dl_") as tmp_dir:
                        dl_path = Path(tmp_dir) / safe_name
                        download_file(dl_url, dl_path, args.timeout)
                        zink_ok, items, detail = stage_zink_from_path(dl_path, zink_dir)
                        status = "PASS" if zink_ok else "WARN"
                        print(f"[fetch-prebuilts] Zink ({tag}): {status} -> {detail}")
                        for item in items:
                            print(f"  - {item}")
            except (
                urllib.error.URLError,
                urllib.error.HTTPError,
                http.client.HTTPException,
                zipfile.BadZipFile,
                tarfile.TarError,
                TimeoutError,
                OSError,
                ValueError,
            ) as exc:
                print(f"[fetch-prebuilts] WARN: Zink download failed: {exc}", file=sys.stderr)

    if (want_radv and not radv_ok) or (want_zink and not zink_ok):
        print_manual_instructions(radv_manual_url, zink_manual_url, args.radv_repo, args.zink_repo)

    if want_radv and not radv_ok:
        return 1
    if (args.zink_only or args.local_zink is not None) and not zink_ok:
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
