#!/usr/bin/env python3
"""Shared ELF64 AArch64 and 16 KB PT_LOAD alignment verifier."""

from __future__ import annotations

import struct
import sys
from pathlib import Path
from typing import BinaryIO, Tuple

sys.dont_write_bytecode = True

ELF_MAGIC = b"\x7fELF"
ELFCLASS64 = 2
ELFDATA2LSB = 1
ET_DYN = 3
EM_AARCH64 = 183
PT_LOAD = 1
PAGE_SIZE_16KB = 0x4000


def verify_elf64_arm64_stream(
    fh: BinaryIO, file_size: int, require_16kb: bool = True
) -> Tuple[bool, str, int]:
    """Validate an ELF64 little-endian AArch64 shared library from a seekable stream.

    Returns (ok, message, load_segment_count).
    """
    try:
        if file_size < 64:
            return False, f"File too small ({file_size} bytes)", 0
        fh.seek(0)
        hdr = fh.read(64)
        if len(hdr) < 64 or hdr[:4] != ELF_MAGIC:
            return False, "Invalid ELF magic", 0
        if hdr[4] != ELFCLASS64 or hdr[5] != ELFDATA2LSB:
            return False, "Expected ELF64 little-endian", 0
        e_type, e_machine = struct.unpack_from("<HH", hdr, 16)
        if e_type != ET_DYN:
            return False, f"Expected ET_DYN (3), got {e_type}", 0
        if e_machine != EM_AARCH64:
            return False, f"Expected EM_AARCH64 (183), got {e_machine}", 0

        e_phoff = struct.unpack_from("<Q", hdr, 32)[0]
        e_phentsize, e_phnum = struct.unpack_from("<HH", hdr, 54)
        ph_table_size = e_phentsize * e_phnum
        if e_phentsize < 56 or e_phnum == 0 or ph_table_size > 4 * 1024 * 1024:
            return False, "Invalid program header table", 0
        if e_phoff < 64 or e_phoff + ph_table_size > file_size:
            return False, "Program header table exceeds file size or overlaps ELF header", 0

        fh.seek(e_phoff)
        ph_bytes = fh.read(ph_table_size)
        if len(ph_bytes) < ph_table_size:
            return False, "Truncated program header table", 0
    except OSError as exc:
        return False, f"I/O error: {exc}", 0

    load_count = 0
    for idx in range(e_phnum):
        base = idx * e_phentsize
        p_type = struct.unpack_from("<I", ph_bytes, base)[0]
        if p_type != PT_LOAD:
            continue
        load_count += 1
        p_offset = struct.unpack_from("<Q", ph_bytes, base + 8)[0]
        p_vaddr = struct.unpack_from("<Q", ph_bytes, base + 16)[0]
        p_align = struct.unpack_from("<Q", ph_bytes, base + 48)[0]
        if require_16kb:
            is_pow2 = p_align > 0 and (p_align & (p_align - 1)) == 0
            if (
                not is_pow2
                or p_align < PAGE_SIZE_16KB
                or (p_align % PAGE_SIZE_16KB) != 0
                or (p_offset % PAGE_SIZE_16KB) != (p_vaddr % PAGE_SIZE_16KB)
            ):
                return (
                    False,
                    f"PT_LOAD[{idx}] not 16 KB aligned (align=0x{p_align:x}, off=0x{p_offset:x}, va=0x{p_vaddr:x})",
                    load_count,
                )

    if load_count == 0:
        return False, "No PT_LOAD segments found", 0
    return True, "OK", load_count


def verify_elf64_arm64_so(path: Path, require_16kb: bool = True) -> Tuple[bool, str, int]:
    """Validate an ELF64 little-endian AArch64 shared library and optional 16 KB alignment.

    Returns (ok, message, load_segment_count).
    """
    if not path.is_file():
        return False, f"File not found: {path}", 0
    try:
        file_size = path.stat().st_size
        with path.open("rb") as fh:
            return verify_elf64_arm64_stream(fh, file_size, require_16kb=require_16kb)
    except OSError as exc:
        return False, f"I/O error: {exc}", 0


if __name__ == "__main__":
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(encoding="utf-8")
    if hasattr(sys.stderr, "reconfigure"):
        sys.stderr.reconfigure(encoding="utf-8", errors="replace")
    cli_args = sys.argv[1:]
    req_16k = "--no-16kb" not in cli_args
    pos_args = [a for a in cli_args if a != "--no-16kb"]
    if len(pos_args) != 1:
        print("Usage: python scripts/elf_utils.py <path-to-so> [--no-16kb]", file=sys.stderr)
        raise SystemExit(2)
    target = Path(pos_args[0])
    ok, msg, loads = verify_elf64_arm64_so(target, require_16kb=req_16k)
    print(f"[elf-utils] {target.name}: {'PASS' if ok else 'FAIL'} ({msg}, PT_LOAD={loads})")
    raise SystemExit(0 if ok else 1)
