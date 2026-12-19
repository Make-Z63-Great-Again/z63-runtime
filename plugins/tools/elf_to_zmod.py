#!/usr/bin/env python3
"""Fail-closed ELF64-AArch64 PIE/EXEC to .zmod v1 converter for Z6III-runtime.

Pure Python 3 standard library. Parses PT_LOAD segments, symbol tables, and
SHT_RELA / PT_DYNAMIC relocations, strictly rejecting:
  - Non-ELF64, non-little-endian, or non-AArch64 (EM_AARCH64 = 183) binaries
  - Relocatable object files (ET_REL) or unknown ELF types (only ET_DYN / ET_EXEC allowed)
  - Any W+X or non-readable PT_LOAD segment
  - Undefined external symbols in .dynsym / .symtab
  - Any relocation other than R_AARCH64_RELATIVE (1027 / 0x403) with sym_idx == 0
  - Missing or invalid entry point (or missing required entry symbol in .symtab)

Emits a self-validated .zmod v1 container via plugins/tools/zmod_pack.py.
"""

from __future__ import annotations

import argparse
import json
import struct
import sys
from pathlib import Path
from typing import List, Sequence

import zmod_pack as zp

# ELF64 constants
ELF_MAGIC = b"\x7fELF"
ELFCLASS64 = 2
ELFDATA2LSB = 1
EV_CURRENT = 1

ET_EXEC = 2
ET_DYN = 3
EM_AARCH64 = 183

PT_NULL = 0
PT_LOAD = 1
PT_DYNAMIC = 2
PT_INTERP = 3
PT_TLS = 7

PF_X = 0x1
PF_W = 0x2
PF_R = 0x4
PF_VALID_MASK = PF_R | PF_W | PF_X

SHT_NULL = 0
SHT_SYMTAB = 2
SHT_STRTAB = 3
SHT_RELA = 4
SHT_NOBITS = 8
SHT_REL = 9
SHT_DYNSYM = 11
SHT_RELR = 19

SHN_UNDEF = 0

DT_NULL = 0
DT_RELA = 7
DT_RELASZ = 8
DT_RELAENT = 9
DT_REL = 17
DT_TEXTREL = 22
DT_JMPREL = 23
DT_RELR = 36

R_AARCH64_RELATIVE = 1027  # 0x403

EHDR_FMT = "<16sHHIQQQIHHHHHH"
PHDR_FMT = "<IIQQQQQQ"
SHDR_FMT = "<IIQQQQIIQQ"
SYM_FMT = "<IBBHQQ"
RELA_FMT = "<QQq"
DYN_FMT = "<Qq"

assert struct.calcsize(EHDR_FMT) == 64
assert struct.calcsize(PHDR_FMT) == 56
assert struct.calcsize(SHDR_FMT) == 64
assert struct.calcsize(SYM_FMT) == 24
assert struct.calcsize(RELA_FMT) == 24
assert struct.calcsize(DYN_FMT) == 16


class ElfConversionError(zp.ZmodValidationError):
    """Raised when an ELF binary cannot be safely converted to a .zmod v1 container."""


def _read_cstr(blob: bytes, offset: int) -> str:
    if offset < 0 or offset >= len(blob):
        return ""
    end = blob.find(b"\x00", offset)
    if end == -1:
        end = len(blob)
    return blob[offset:end].decode("utf-8", errors="replace")


def _parse_rela_bytes(
    rela_data: bytes,
    *,
    base_vma: int,
    relocs_out: List[zp.RelocSpec],
) -> None:
    if len(rela_data) % 24 != 0:
        raise ElfConversionError("malformed RELA table size (not a multiple of 24)")
    for off in range(0, len(rela_data), 24):
        r_offset, r_info, r_addend = struct.unpack_from(RELA_FMT, rela_data, off)
        r_type = r_info & 0xFFFFFFFF
        r_sym = r_info >> 32
        if r_type != R_AARCH64_RELATIVE:
            raise ElfConversionError(
                f"unsupported relocation type {r_type:#x}; only R_AARCH64_RELATIVE (0x403) is allowed"
            )
        if r_sym != 0:
            raise ElfConversionError(
                f"R_AARCH64_RELATIVE relocation must have symbol index 0 (got {r_sym})"
            )
        dest_offset = r_offset - base_vma
        target_offset = r_addend - base_vma
        if dest_offset < 0 or target_offset < 0:
            raise ElfConversionError(
                f"relocation out of bounds (dest={dest_offset:#x}, target={target_offset:#x})"
            )
        relocs_out.append(
            zp.RelocSpec(
                dest_offset=dest_offset,
                target_offset=target_offset,
                reloc_type=zp.ZMOD_RELOC_RELATIVE64,
            )
        )


def convert_elf_to_zmod(
    elf_bytes: bytes,
    *,
    target_fw_sha256_hex: str,
    kind: int = zp.ZMOD_KIND_APP,
    abi_version: int = zp.ZMOD_ABI_VERSION_1,
    stack_size: int = 16 * 1024,
    required_caps: int = zp.ZMOD_CAP_LOG,
    entry_symbol: str | None = "zmod_entry",
) -> bytes:
    """Convert an AArch64 PIE/EXEC ELF64 image into a validated .zmod v1 binary."""
    if len(elf_bytes) < 64:
        raise ElfConversionError("file too short to be an ELF64 binary")

    (
        e_ident,
        e_type,
        e_machine,
        e_version,
        e_entry,
        e_phoff,
        e_shoff,
        _e_flags,
        e_ehsize,
        e_phentsize,
        e_phnum,
        e_shentsize,
        e_shnum,
        _e_shstrndx,
    ) = struct.unpack_from(EHDR_FMT, elf_bytes, 0)

    if e_ident[:4] != ELF_MAGIC:
        raise ElfConversionError("invalid ELF magic")
    if e_ident[4] != ELFCLASS64:
        raise ElfConversionError(f"unsupported ELF class {e_ident[4]} (require ELF64)")
    if e_ident[5] != ELFDATA2LSB:
        raise ElfConversionError(f"unsupported ELF endianness {e_ident[5]} (require little-endian)")
    if e_ident[6] != EV_CURRENT or e_version != EV_CURRENT:
        raise ElfConversionError("invalid ELF version")
    if e_ehsize != 64:
        raise ElfConversionError(f"invalid ELF64 header size {e_ehsize}")
    if e_machine != EM_AARCH64:
        raise ElfConversionError(
            f"unsupported machine architecture {e_machine} (require EM_AARCH64=183)"
        )
    if e_type not in (ET_DYN, ET_EXEC):
        raise ElfConversionError(
            f"unsupported ELF type {e_type} (require ET_DYN=3 or ET_EXEC=2)"
        )
    if e_phnum == 0 or e_phentsize != 56:
        raise ElfConversionError("missing or invalid ELF64 program header table")
    if e_phoff + e_phnum * e_phentsize > len(elf_bytes):
        raise ElfConversionError("truncated ELF64 program header table")

    load_phdrs = []
    dyn_phdr = None
    for i in range(e_phnum):
        p_type, p_flags, p_offset, p_vaddr, _p_paddr, p_filesz, p_memsz, p_align = (
            struct.unpack_from(PHDR_FMT, elf_bytes, e_phoff + i * e_phentsize)
        )
        if p_type in (PT_INTERP, PT_TLS) and p_memsz > 0:
            raise ElfConversionError(f"prohibited program header type {p_type} (INTERP/TLS)")
        if p_type == PT_DYNAMIC:
            dyn_phdr = (p_offset, p_vaddr, p_filesz, p_memsz)
            continue
        if p_type != PT_LOAD:
            continue

        if p_flags & ~PF_VALID_MASK:
            raise ElfConversionError(f"PT_LOAD {i}: unknown flags {p_flags:#x}")
        if (p_flags & PF_R) == 0:
            raise ElfConversionError(f"PT_LOAD {i}: segment must be readable")
        if (p_flags & (PF_W | PF_X)) == (PF_W | PF_X):
            raise ElfConversionError(f"PT_LOAD {i}: W+X segment prohibited")
        if p_filesz > p_memsz:
            raise ElfConversionError(f"PT_LOAD {i}: p_filesz > p_memsz")
        if p_filesz > 0 and (p_offset + p_filesz > len(elf_bytes)):
            raise ElfConversionError(f"PT_LOAD {i}: file range out of bounds")
        if p_memsz == 0:
            continue

        load_phdrs.append(
            {
                "index": i,
                "flags": p_flags,
                "offset": p_offset,
                "vaddr": p_vaddr,
                "filesz": p_filesz,
                "memsz": p_memsz,
                "align": p_align,
            }
        )

    if not load_phdrs:
        raise ElfConversionError("no non-empty PT_LOAD segments in ELF")
    if len(load_phdrs) > zp.ZMOD_MAX_SEGMENTS:
        raise ElfConversionError(
            f"too many PT_LOAD segments ({len(load_phdrs)} > {zp.ZMOD_MAX_SEGMENTS})"
        )

    load_phdrs.sort(key=lambda ph: ph["vaddr"])
    base_vma = load_phdrs[0]["vaddr"]
    if base_vma % zp.ZMOD_PAGE_SIZE != 0:
        raise ElfConversionError(f"base VMA {base_vma:#x} is not 4 KiB page-aligned")

    segments: List[zp.SegmentSpec] = []
    for ph in load_phdrs:
        mem_offset = ph["vaddr"] - base_vma
        if mem_offset % zp.ZMOD_PAGE_SIZE != 0:
            raise ElfConversionError(
                f"PT_LOAD {ph['index']}: mem_offset {mem_offset:#x} is not 4 KiB page-aligned"
            )
        zflags = 0
        if ph["flags"] & PF_R:
            zflags |= zp.ZMOD_SEG_R
        if ph["flags"] & PF_W:
            zflags |= zp.ZMOD_SEG_W
        if ph["flags"] & PF_X:
            zflags |= zp.ZMOD_SEG_X
        data = elf_bytes[ph["offset"] : ph["offset"] + ph["filesz"]]
        segments.append(
            zp.SegmentSpec(
                mem_offset=mem_offset,
                data=data,
                mem_size=ph["memsz"],
                flags=zflags,
                align=zp.ZMOD_PAGE_SIZE,
            )
        )

    # Parse section headers if present: validate symbols and collect relocations
    shdrs = []
    if e_shnum > 0:
        if e_shentsize != 64 or e_shoff + e_shnum * e_shentsize > len(elf_bytes):
            raise ElfConversionError("truncated or invalid ELF64 section header table")
        for i in range(e_shnum):
            shdrs.append(struct.unpack_from(SHDR_FMT, elf_bytes, e_shoff + i * e_shentsize))

    has_symtab = False
    found_entry_sym = False
    entry_sym_vma: int | None = None
    relocs: List[zp.RelocSpec] = []
    saw_shdr_rela = False

    for sh_idx, sh in enumerate(shdrs):
        (
            _sh_name,
            sh_type,
            _sh_flags,
            _sh_addr,
            sh_offset,
            sh_size,
            sh_link,
            _sh_info,
            _sh_addralign,
            sh_entsize,
        ) = sh

        # NOBITS sections occupy memory only. PT_LOAD bounds are checked above.
        if sh_type not in (SHT_NULL, SHT_NOBITS) and sh_size > 0:
            if sh_offset + sh_size > len(elf_bytes):
                raise ElfConversionError(f"section {sh_idx}: out of file bounds")

        if sh_type in (SHT_REL, SHT_RELR):
            raise ElfConversionError(
                f"section {sh_idx}: unsupported relocation section type {sh_type} (only RELA allowed)"
            )

        if sh_type == SHT_RELA:
            if sh_entsize not in (0, 24):
                raise ElfConversionError(f"section {sh_idx}: invalid RELA entsize {sh_entsize}")
            saw_shdr_rela = True
            _parse_rela_bytes(
                elf_bytes[sh_offset : sh_offset + sh_size],
                base_vma=base_vma,
                relocs_out=relocs,
            )

        if sh_type in (SHT_SYMTAB, SHT_DYNSYM) and sh_size > 0:
            if sh_entsize not in (0, 24) or sh_size % 24 != 0:
                raise ElfConversionError(f"section {sh_idx}: invalid symbol table size")
            strtab = b""
            if 0 < sh_link < len(shdrs):
                str_sh = shdrs[sh_link]
                if str_sh[1] == SHT_STRTAB and str_sh[4] + str_sh[5] <= len(elf_bytes):
                    strtab = elf_bytes[str_sh[4] : str_sh[4] + str_sh[5]]

            num_syms = sh_size // 24
            if sh_type == SHT_SYMTAB and num_syms > 1:
                has_symtab = True

            for sym_i in range(num_syms):
                st_name, _st_info, _st_other, st_shndx, st_value, _st_size = struct.unpack_from(
                    SYM_FMT, elf_bytes, sh_offset + sym_i * 24
                )
                sym_name = _read_cstr(strtab, st_name) if st_name else ""
                if sym_i > 0 and st_shndx == SHN_UNDEF and st_name != 0:
                    raise ElfConversionError(
                        f"undefined external symbol '{sym_name}' is prohibited in freestanding .zmod"
                    )
                if entry_symbol and sym_name == entry_symbol and st_shndx != SHN_UNDEF:
                    found_entry_sym = True
                    entry_sym_vma = st_value

    # Also check PT_DYNAMIC for prohibited relocation tags or stripped-SHDR RELA tables
    if dyn_phdr is not None:
        dyn_off, _dyn_vaddr, dyn_filesz, _dyn_memsz = dyn_phdr
        if dyn_off + dyn_filesz > len(elf_bytes):
            raise ElfConversionError("PT_DYNAMIC range out of bounds")
        dt_rela_vma: int | None = None
        dt_relasz = 0
        dt_relaent = 24
        for off in range(0, dyn_filesz - (dyn_filesz % 16), 16):
            d_tag, d_val = struct.unpack_from(DYN_FMT, elf_bytes, dyn_off + off)
            if d_tag == DT_NULL:
                break
            if d_tag in (DT_REL, DT_RELR, DT_JMPREL, DT_TEXTREL) and d_val != 0:
                raise ElfConversionError(
                    f"unsupported dynamic relocation tag {d_tag:#x} in PT_DYNAMIC"
                )
            elif d_tag == DT_RELA:
                dt_rela_vma = d_val
            elif d_tag == DT_RELASZ:
                dt_relasz = d_val
            elif d_tag == DT_RELAENT:
                dt_relaent = d_val

        if not saw_shdr_rela and dt_rela_vma is not None and dt_relasz > 0:
            if dt_relaent != 24:
                raise ElfConversionError(f"invalid DT_RELAENT {dt_relaent}")
            mapped = None
            for ph in load_phdrs:
                if ph["vaddr"] <= dt_rela_vma and dt_rela_vma + dt_relasz <= ph["vaddr"] + ph["filesz"]:
                    file_off = ph["offset"] + (dt_rela_vma - ph["vaddr"])
                    mapped = elf_bytes[file_off : file_off + dt_relasz]
                    break
            if mapped is None:
                raise ElfConversionError("DT_RELA table not mapped inside file-backed PT_LOAD")
            _parse_rela_bytes(mapped, base_vma=base_vma, relocs_out=relocs)

    # Validate entry point symbol and address
    if has_symtab and entry_symbol is not None:
        if not found_entry_sym:
            raise ElfConversionError(f"missing entry point symbol '{entry_symbol}'")
        if entry_sym_vma != e_entry:
            raise ElfConversionError(
                f"entry point address mismatch: e_entry={e_entry:#x} vs {entry_symbol}={entry_sym_vma:#x}"
            )

    if e_entry < base_vma:
        raise ElfConversionError("missing or invalid entry point below base VMA")
    entry_offset = e_entry - base_vma
    if entry_offset % 4 != 0:
        raise ElfConversionError(f"entry point offset {entry_offset:#x} is not 4-byte aligned")

    entry_in_rx = any(
        (seg.flags & zp.ZMOD_SEG_X)
        and seg.mem_offset <= entry_offset
        and entry_offset + 4 <= seg.mem_offset + len(seg.data)
        for seg in segments
    )
    if not entry_in_rx:
        raise ElfConversionError(
            f"missing or invalid entry point: offset {entry_offset:#x} not inside file-backed executable segment"
        )

    return zp.pack_zmod(
        target_fw_sha256_hex=target_fw_sha256_hex,
        kind=kind,
        abi_version=abi_version,
        entry_offset=entry_offset,
        stack_size=stack_size,
        required_caps=required_caps,
        segments=segments,
        relocs=relocs,
    )


def _parse_int(val: str) -> int:
    return int(val, 0)


def main(argv: Sequence[str] | None = None) -> int:
    parser = argparse.ArgumentParser(
        description="Convert an AArch64 PIE ELF module into a verified .zmod v1 package."
    )
    parser.add_argument("elf_path", type=Path, help="Input AArch64 PIE/EXEC ELF path")
    parser.add_argument("-o", "--output", type=Path, required=True, help="Output .zmod file path")
    parser.add_argument(
        "--target-fw-sha256",
        default="11" * 32,
        help="64-hex-char target firmware SHA-256 (default: dummy 11..11 for dev/test)",
    )
    parser.add_argument(
        "--kind",
        choices=("app", "ext"),
        default="app",
        help="Module lifecycle kind: 'app' (foreground) or 'ext' (resident)",
    )
    parser.add_argument("--abi-version", type=int, default=zp.ZMOD_ABI_VERSION_1)
    parser.add_argument("--stack-size", type=_parse_int, default=16 * 1024)
    parser.add_argument("--caps", type=_parse_int, default=zp.ZMOD_CAP_LOG)
    parser.add_argument(
        "--entry-symbol",
        default="zmod_entry",
        help="Required entry symbol name when .symtab is present (empty string to skip name check)",
    )

    args = parser.parse_args(argv)
    kind = zp.ZMOD_KIND_APP if args.kind == "app" else zp.ZMOD_KIND_EXT
    entry_sym = args.entry_symbol if args.entry_symbol else None

    try:
        elf_bytes = args.elf_path.read_bytes()
        zmod_blob = convert_elf_to_zmod(
            elf_bytes,
            target_fw_sha256_hex=args.target_fw_sha256,
            kind=kind,
            abi_version=args.abi_version,
            stack_size=args.stack_size,
            required_caps=args.caps,
            entry_symbol=entry_sym,
        )
        report = zp.validate_zmod(zmod_blob, expected_fw_sha256_hex=args.target_fw_sha256)
    except zp.ZmodValidationError as exc:
        print(f"REJECTED: {exc}", file=sys.stderr)
        return 2

    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_bytes(zmod_blob)
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
