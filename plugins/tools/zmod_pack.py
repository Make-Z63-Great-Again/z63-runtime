#!/usr/bin/env python3
"""Fail-closed .zmod v1 container packer and validator for Z6III-runtime.

Pure Python 3 standard library. Mirrors include/zmod_abi.h and plugins/ZMOD_FORMAT.md.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import struct
import sys
from dataclasses import dataclass
from pathlib import Path
from typing import Iterable, List, Sequence

ZMOD_MAGIC = b"Z63MOD\x00\x00"
ZMOD_FORMAT_VERSION = 1
ZMOD_HEADER_SIZE = 128
ZMOD_ABI_VERSION_1 = 1
ZMOD_ISA_AARCH64 = 1

ZMOD_KIND_APP = 1
ZMOD_KIND_EXT = 2

ZMOD_SEG_R = 1
ZMOD_SEG_W = 2
ZMOD_SEG_X = 4
ZMOD_SEG_VALID_MASK = ZMOD_SEG_R | ZMOD_SEG_W | ZMOD_SEG_X

ZMOD_RELOC_RELATIVE64 = 1

ZMOD_MAX_SEGMENTS = 4
ZMOD_MAX_RELOCS = 1024
ZMOD_PAGE_SIZE = 4096
ZMOD_MAX_FILE_SIZE = 1024 * 1024
ZMOD_MAX_IMAGE_SIZE = 4 * 1024 * 1024
ZMOD_MIN_STACK_SIZE = 8 * 1024
ZMOD_MAX_STACK_SIZE = 256 * 1024

ZMOD_CAP_LOG = 1 << 0
ZMOD_CAP_MEM = 1 << 1
ZMOD_CAP_CARD_FS = 1 << 2
ZMOD_CAP_TASKS = 1 << 3
ZMOD_CAP_UI_MENU = 1 << 4
ZMOD_CAP_OVERLAY = 1 << 5
ZMOD_CAP_RAM_TABLE = 1 << 6
ZMOD_CAP_SENSOR = 1 << 7
ZMOD_CAP_MEDIA_META = 1 << 8
ZMOD_CAP_BLE = 1 << 9
Z63_CAP_BLE = ZMOD_CAP_BLE

HEADER_FMT = "<8sHHHHHHI32s32sIIIIQ16s"
SEG_FMT = "<6I"
RELOC_FMT = "<IIQ"

assert struct.calcsize(HEADER_FMT) == ZMOD_HEADER_SIZE
assert struct.calcsize(SEG_FMT) == 24
assert struct.calcsize(RELOC_FMT) == 16


class ZmodValidationError(ValueError):
    """Raised when a .zmod container violates any structural or safety invariant."""


@dataclass(frozen=True)
class SegmentSpec:
    mem_offset: int
    data: bytes
    mem_size: int
    flags: int
    align: int = ZMOD_PAGE_SIZE


@dataclass(frozen=True)
class RelocSpec:
    dest_offset: int
    target_offset: int
    reloc_type: int = ZMOD_RELOC_RELATIVE64


def _is_power_of_two(n: int) -> bool:
    return n > 0 and (n & (n - 1)) == 0


def _align_up(val: int, align: int) -> int:
    return (val + align - 1) & ~(align - 1)


def _page_range(start: int, size: int) -> tuple[int, int]:
    if size == 0:
        return (start // ZMOD_PAGE_SIZE, start // ZMOD_PAGE_SIZE)
    first_page = start // ZMOD_PAGE_SIZE
    last_page = (start + size - 1) // ZMOD_PAGE_SIZE
    return (first_page, last_page)


def pack_zmod(
    *,
    target_fw_sha256_hex: str,
    kind: int,
    abi_version: int,
    entry_offset: int,
    stack_size: int,
    required_caps: int,
    segments: Sequence[SegmentSpec],
    relocs: Sequence[RelocSpec] = (),
) -> bytes:
    """Pack and immediately self-validate a .zmod v1 binary."""
    try:
        target_sha = bytes.fromhex(target_fw_sha256_hex)
    except ValueError as exc:
        raise ZmodValidationError("target_fw_sha256 must be valid hex") from exc
    if len(target_sha) != 32:
        raise ZmodValidationError("target_fw_sha256 must be 32 bytes (64 hex chars)")

    if not (1 <= len(segments) <= ZMOD_MAX_SEGMENTS):
        raise ZmodValidationError(f"segment_count must be 1..{ZMOD_MAX_SEGMENTS}")
    if len(relocs) > ZMOD_MAX_RELOCS:
        raise ZmodValidationError(f"reloc_count exceeds {ZMOD_MAX_RELOCS}")

    tables_end = (
        ZMOD_HEADER_SIZE
        + len(segments) * struct.calcsize(SEG_FMT)
        + len(relocs) * struct.calcsize(RELOC_FMT)
    )
    cursor = _align_up(tables_end, 16)

    seg_table = bytearray()
    payload = bytearray(b"\x00" * (cursor - tables_end))
    max_mem_end = 0

    for seg in segments:
        file_size = len(seg.data)
        if file_size > seg.mem_size:
            raise ZmodValidationError("segment file_size exceeds mem_size")
        file_offset = cursor if file_size > 0 else 0
        if file_size > 0:
            payload.extend(seg.data)
            cursor += file_size
            pad = _align_up(cursor, 16) - cursor
            if pad:
                payload.extend(b"\x00" * pad)
                cursor += pad
        seg_table.extend(
            struct.pack(
                SEG_FMT,
                seg.mem_offset,
                file_offset,
                file_size,
                seg.mem_size,
                seg.flags,
                seg.align,
            )
        )
        max_mem_end = max(max_mem_end, seg.mem_offset + seg.mem_size)

    loaded_image_size = _align_up(max_mem_end, ZMOD_PAGE_SIZE)

    reloc_table = bytearray()
    for r in relocs:
        reloc_table.extend(struct.pack(RELOC_FMT, r.dest_offset, r.reloc_type, r.target_offset))

    body = bytes(seg_table) + bytes(reloc_table) + bytes(payload)
    total_file_size = ZMOD_HEADER_SIZE + len(body)
    body_sha = hashlib.sha256(body).digest()

    header = struct.pack(
        HEADER_FMT,
        ZMOD_MAGIC,
        ZMOD_FORMAT_VERSION,
        ZMOD_HEADER_SIZE,
        abi_version,
        ZMOD_ISA_AARCH64,
        kind,
        len(segments),
        len(relocs),
        target_sha,
        body_sha,
        total_file_size,
        loaded_image_size,
        entry_offset,
        stack_size,
        required_caps,
        b"\x00" * 16,
    )
    blob = header + body
    validate_zmod(blob, expected_fw_sha256_hex=target_fw_sha256_hex)
    return blob


def validate_zmod(
    blob: bytes,
    *,
    expected_fw_sha256_hex: str | None = None,
    max_abi_version: int | None = ZMOD_ABI_VERSION_1,
) -> dict:
    """Strictly validate a .zmod v1 image. Raises ZmodValidationError on any violation."""
    if len(blob) < ZMOD_HEADER_SIZE:
        raise ZmodValidationError("file shorter than 128-byte header")
    if len(blob) > ZMOD_MAX_FILE_SIZE:
        raise ZmodValidationError(f"file exceeds max size {ZMOD_MAX_FILE_SIZE}")

    (
        magic,
        format_version,
        header_size,
        abi_version,
        isa,
        kind,
        seg_count,
        reloc_count,
        target_sha,
        body_sha,
        total_file_size,
        loaded_image_size,
        entry_offset,
        stack_size,
        required_caps,
        reserved,
    ) = struct.unpack_from(HEADER_FMT, blob, 0)

    if magic != ZMOD_MAGIC:
        raise ZmodValidationError("invalid magic")
    if format_version != ZMOD_FORMAT_VERSION:
        raise ZmodValidationError(f"unsupported format_version {format_version}")
    if header_size != ZMOD_HEADER_SIZE:
        raise ZmodValidationError(f"invalid header_size {header_size}")
    if abi_version < ZMOD_ABI_VERSION_1 or (
        max_abi_version is not None and abi_version > max_abi_version
    ):
        raise ZmodValidationError(f"invalid abi_version {abi_version}")
    if isa != ZMOD_ISA_AARCH64:
        raise ZmodValidationError(f"unsupported isa {isa}")
    if kind not in (ZMOD_KIND_APP, ZMOD_KIND_EXT):
        raise ZmodValidationError(f"invalid kind {kind}")
    if not (1 <= seg_count <= ZMOD_MAX_SEGMENTS):
        raise ZmodValidationError(f"invalid segment_count {seg_count}")
    if reloc_count > ZMOD_MAX_RELOCS:
        raise ZmodValidationError(f"invalid reloc_count {reloc_count}")
    if reserved != b"\x00" * 16:
        raise ZmodValidationError("reserved header bytes must be zero")
    if total_file_size != len(blob):
        raise ZmodValidationError(
            f"total_file_size mismatch: header={total_file_size}, actual={len(blob)}"
        )
    if loaded_image_size == 0 or loaded_image_size > ZMOD_MAX_IMAGE_SIZE:
        raise ZmodValidationError(f"invalid loaded_image_size {loaded_image_size}")
    if loaded_image_size % ZMOD_PAGE_SIZE != 0:
        raise ZmodValidationError("loaded_image_size must be 4 KiB aligned")
    if not (ZMOD_MIN_STACK_SIZE <= stack_size <= ZMOD_MAX_STACK_SIZE):
        raise ZmodValidationError(f"stack_size {stack_size} out of bounds")
    if stack_size % ZMOD_PAGE_SIZE != 0:
        raise ZmodValidationError("stack_size must be 4 KiB aligned")

    if expected_fw_sha256_hex is not None:
        if target_sha.hex() != expected_fw_sha256_hex.lower():
            raise ZmodValidationError("target_fw_sha256 mismatch")

    actual_body_sha = hashlib.sha256(blob[ZMOD_HEADER_SIZE:]).digest()
    if actual_body_sha != body_sha:
        raise ZmodValidationError("body_sha256 mismatch")

    seg_table_off = ZMOD_HEADER_SIZE
    reloc_table_off = seg_table_off + seg_count * struct.calcsize(SEG_FMT)
    tables_end = reloc_table_off + reloc_count * struct.calcsize(RELOC_FMT)
    if tables_end > len(blob):
        raise ZmodValidationError("truncated segment/relocation tables")

    parsed_segs = []
    mem_ranges: List[tuple[int, int, int]] = []
    file_ranges: List[tuple[int, int]] = []
    page_perms: dict[int, int] = {}

    for i in range(seg_count):
        mem_off, file_off, file_sz, mem_sz, flags, align = struct.unpack_from(
            SEG_FMT, blob, seg_table_off + i * struct.calcsize(SEG_FMT)
        )
        if flags & ~ZMOD_SEG_VALID_MASK:
            raise ZmodValidationError(f"segment {i}: unknown flags {flags:#x}")
        if (flags & ZMOD_SEG_R) == 0:
            raise ZmodValidationError(f"segment {i}: must be readable")
        if (flags & (ZMOD_SEG_W | ZMOD_SEG_X)) == (ZMOD_SEG_W | ZMOD_SEG_X):
            raise ZmodValidationError(f"segment {i}: W+X prohibited")
        if not _is_power_of_two(align) or align < ZMOD_PAGE_SIZE:
            raise ZmodValidationError(f"segment {i}: invalid align {align}")
        if mem_off % align != 0:
            raise ZmodValidationError(f"segment {i}: mem_offset not aligned to {align}")
        if mem_sz == 0 or file_sz > mem_sz:
            raise ZmodValidationError(f"segment {i}: invalid sizes file={file_sz} mem={mem_sz}")
        if mem_off + mem_sz > loaded_image_size:
            raise ZmodValidationError(f"segment {i}: exceeds loaded_image_size")

        # Check memory overlap & page-permission isolation
        for prev_start, prev_end, _ in mem_ranges:
            if not (mem_off + mem_sz <= prev_start or mem_off >= prev_end):
                raise ZmodValidationError(f"segment {i}: memory overlap")
        mem_ranges.append((mem_off, mem_off + mem_sz, flags))

        first_p, last_p = _page_range(mem_off, mem_sz)
        for p in range(first_p, last_p + 1):
            if p in page_perms and page_perms[p] != flags:
                raise ZmodValidationError(f"segment {i}: mixed permissions on page {p}")
            page_perms[p] = flags

        if file_sz > 0:
            if file_off < tables_end or file_off + file_sz > len(blob):
                raise ZmodValidationError(f"segment {i}: file range out of bounds")
            for f_start, f_end in file_ranges:
                if not (file_off + file_sz <= f_start or file_off >= f_end):
                    raise ZmodValidationError(f"segment {i}: file data overlap")
            file_ranges.append((file_off, file_off + file_sz))

        parsed_segs.append(
            {
                "index": i,
                "mem_offset": mem_off,
                "file_offset": file_off,
                "file_size": file_sz,
                "mem_size": mem_sz,
                "flags": flags,
                "align": align,
            }
        )

    # Validate entry_offset lies in file-backed executable code
    if entry_offset % 4 != 0:
        raise ZmodValidationError("entry_offset must be 4-byte aligned")
    entry_ok = False
    for s in parsed_segs:
        if (s["flags"] & ZMOD_SEG_X) and s["mem_offset"] <= entry_offset < s["mem_offset"] + s["file_size"]:
            if entry_offset + 4 <= s["mem_offset"] + s["file_size"]:
                entry_ok = True
                break
    if not entry_ok:
        raise ZmodValidationError("entry_offset not within file-backed executable segment")

    # Validate relocations
    seen_dests = set()
    for i in range(reloc_count):
        dest_off, rtype, target_off = struct.unpack_from(
            RELOC_FMT, blob, reloc_table_off + i * struct.calcsize(RELOC_FMT)
        )
        if rtype != ZMOD_RELOC_RELATIVE64:
            raise ZmodValidationError(f"reloc {i}: unsupported type {rtype}")
        if dest_off % 8 != 0:
            raise ZmodValidationError(f"reloc {i}: dest_offset not 8-byte aligned")
        if dest_off in seen_dests:
            raise ZmodValidationError(f"reloc {i}: duplicate dest_offset {dest_off:#x}")
        seen_dests.add(dest_off)

        dest_ok = any(
            (s["flags"] & ZMOD_SEG_W)
            and s["mem_offset"] <= dest_off
            and dest_off + 8 <= s["mem_offset"] + s["file_size"]
            for s in parsed_segs
        )
        if not dest_ok:
            raise ZmodValidationError(f"reloc {i}: dest_offset not in file-backed writable segment")

        target_ok = any(
            s["mem_offset"] <= target_off < s["mem_offset"] + s["mem_size"]
            for s in parsed_segs
        )
        if not target_ok:
            raise ZmodValidationError(f"reloc {i}: target_offset outside readable segments")

    return {
        "status": "VALID",
        "format_version": format_version,
        "abi_version": abi_version,
        "isa": isa,
        "kind": "APP" if kind == ZMOD_KIND_APP else "EXT",
        "target_fw_sha256": target_sha.hex(),
        "body_sha256": body_sha.hex(),
        "total_file_size": total_file_size,
        "loaded_image_size": loaded_image_size,
        "entry_offset": entry_offset,
        "stack_size": stack_size,
        "required_caps": hex(required_caps),
        "segments": parsed_segs,
        "reloc_count": reloc_count,
    }


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Validate a .zmod v1 module package.")
    sub = parser.add_subparsers(dest="cmd", required=True)

    p_val = sub.add_parser("validate", help="Validate an existing .zmod file")
    p_val.add_argument("path", type=Path)
    p_val.add_argument("--expected-fw-sha256", default=None)

    args = parser.parse_args(argv)
    if args.cmd == "validate":
        data = args.path.read_bytes()
        try:
            report = validate_zmod(data, expected_fw_sha256_hex=args.expected_fw_sha256)
        except ZmodValidationError as exc:
            print(f"REJECTED: {exc}", file=sys.stderr)
            return 2
        print(json.dumps(report, indent=2))
        return 0
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
