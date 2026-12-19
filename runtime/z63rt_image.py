#!/usr/bin/env python3
"""Build and validate the Issue #1 AArch64 Boot and Port containers."""

import sys
from pathlib import Path
sys.path[:0] = [str(Path(__file__).resolve().parents[1] / d) for d in ['plugins/tools']]

import argparse
import json
import hashlib
import struct
import tomllib

from elf_to_zmod import EHDR_FMT, PHDR_FMT, SHDR_FMT

MAGIC = {"boot": b"Z63BOOT\0", "port": b"Z63PORT\0"}
HEADER = struct.Struct("<8s4HI64s32s")
TABLE = struct.Struct("<6I")
PAYLOAD = HEADER.size + TABLE.size
PAGE = 4096
LIMIT = 1024 * 1024


def align_page(value):
    return (value + PAGE - 1) & -PAGE


def text_contains(base, size, entry):
    return entry % 4 == 0 and base <= entry <= base + size - 4 < (1 << 64) - 4


def validate_branches(text):
    for pc, (insn,) in enumerate(struct.iter_unpack("<I", text)):
        if insn & 0x7c000000 == 0x14000000:
            bits, field = 26, insn
        elif insn & 0xff000000 == 0x54000000 or insn & 0x7e000000 == 0x34000000:
            bits, field = 19, insn >> 5
        elif insn & 0x7e000000 == 0x36000000:
            bits, field = 14, insn >> 5
        else:
            continue
        sign = 1 << (bits - 1)
        target = pc + (field & (sign - 1)) - (field & sign)
        if not 0 <= target < len(text) // 4:
            raise ValueError("direct branch outside .text")


def validate(blob, kind, identity=None):
    if not PAYLOAD < len(blob) <= LIMIT:
        raise ValueError("image size")
    magic, version, abi, arch, count, size, target, digest = HEADER.unpack_from(blob)
    if (magic, version, abi, arch, count, size) != (MAGIC[kind], 1, 2 if kind == "port" else 1, 1, 2, len(blob)):
        raise ValueError("image header")
    expected = identity if kind == "port" else bytes(64)
    if target != expected or (kind == "port" and
                              (not target[0] or not target[16] or not any(target[32:]))):
        raise ValueError("target identity")
    entry, text_off, text_size, ro_off, ro_size, reserved = TABLE.unpack_from(blob, HEADER.size)
    data = blob[PAYLOAD:]
    if (reserved or text_off or text_size % 4 or not text_contains(0, text_size, entry)
            or align_page(text_size) != ro_off or not 0 < ro_off < len(data)
            or ro_size != len(data) - ro_off or any(data[text_size:ro_off])):
        raise ValueError("segment or entry bounds")
    if hashlib.sha256(blob[HEADER.size:]).digest() != digest:
        raise ValueError("image digest")
    validate_branches(data[:text_size])
    return entry


def elf_image(blob, *, firmware_loader=False):
    """Audit the Loader's RX segment or the card image's separate PT_LOADs."""
    eh = struct.unpack_from(EHDR_FMT, blob)
    if eh[0][:7] != b"\x7fELF\x02\x01\x01" or eh[1:4] != (2, 183, 1):
        raise ValueError("expected linked AArch64 ELF64")
    entry, phoff, shoff = eh[4:7]
    _, phsize, phnum, shsize, shnum, names_idx = eh[8:]
    if phsize != 56 or shsize != 64 or names_idx >= shnum or phnum != (1 if firmware_loader else 2):
        raise ValueError("ELF table shape")
    sections = [struct.unpack_from(SHDR_FMT, blob, shoff + n * shsize) for n in range(shnum)]
    names_off, names_size = sections[names_idx][4:6]
    names = blob[names_off:names_off + names_size]
    alloc = {}
    for name_off, typ, flags, va, off, size, *_ in sections:
        if typ in (4, 9, 19) and size:
            raise ValueError("relocations forbidden")
        if flags & 4 and not flags & 2:
            raise ValueError("non-allocated executable section")
        if not size or not flags & 2:
            continue
        end = names.find(b"\0", name_off)
        name = bytes(names[name_off:end])
        if end < 0 or (name, typ, flags & ~0x30) not in ((b".text", 1, 6), (b".rodata", 1, 2)) or name in alloc:
            raise ValueError("unexpected allocated section")
        alloc[name] = (va, off, size)
    if alloc.keys() != {b".text", b".rodata"}:
        raise ValueError("missing image sections")
    text_va, text_off, text_size = alloc[b".text"]
    ro_va, ro_off, ro_size = alloc[b".rodata"]
    if text_va or text_size % 4 or not text_contains(text_va, text_size, entry) or ro_va != align_page(text_size):
        raise ValueError("ELF text, entry or rodata bounds")
    if firmware_loader:
        if ro_off != text_off + ro_va or any(blob[text_off + text_size:ro_off]):
            raise ValueError("Loader rodata placement or padding")
        segments = [(5, (text_va, text_off, ro_off + ro_size - text_off))]
    else:
        segments = [(5, alloc[b".text"]), (4, alloc[b".rodata"])]
    for idx, (flags, expected) in enumerate(segments):
        typ, perms, off, va, pa, filesz, memsz, alignment = struct.unpack_from(
            PHDR_FMT, blob, phoff + idx * phsize
        )
        if (typ != 1 or perms != flags or va != pa or alignment != PAGE
                or off % PAGE != va % PAGE or memsz != filesz or off + filesz > len(blob)
                or (va, off, filesz) != expected):
            raise ValueError("unexpected load segment")
    text = blob[text_off:text_off + text_size]
    validate_branches(text)
    return entry, text, blob[ro_off:ro_off + ro_size]


def build(blob, kind, identity=None):
    entry, text, rodata = elf_image(blob)
    ro_off = align_page(len(text))
    body = TABLE.pack(entry, 0, len(text), ro_off, len(rodata), 0)
    body += text.ljust(ro_off, b"\0") + rodata
    target = identity if kind == "port" else bytes(64)
    if target is None or len(target) != 64:
        raise ValueError("Port identity required")
    result = HEADER.pack(MAGIC[kind], 1, 2 if kind == "port" else 1, 1, 2, HEADER.size + len(body), target,
                         hashlib.sha256(body).digest()) + body
    validate(result, kind, identity)
    return result


def profile_identity(profile):
    target = tomllib.loads(profile.read_text())["target"]
    model, version = target["model"], target["firmware_version"]
    digest = bytes.fromhex(target["eg_sha256"])
    if (target["component"] != "EG" or len(digest) != 32 or
            not 0 < len(model.encode("ascii")) < 16 or
            not 0 < len(version.encode("ascii")) < 16):
        raise ValueError("invalid EG profile identity")
    return model.encode().ljust(16, b"\0") + version.encode().ljust(16, b"\0") + digest


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("build", "validate", "audit", "profile"))
    parser.add_argument("input", type=Path)
    parser.add_argument("-o", type=Path)
    parser.add_argument("--kind", choices=MAGIC, default="boot")
    parser.add_argument("--profile", type=Path)
    parser.add_argument("--firmware-loader", action="store_true")
    args = parser.parse_args()
    if args.firmware_loader and args.action != "audit":
        parser.error("--firmware-loader requires audit")
    try:
        if args.action == "profile":
            identity = profile_identity(args.input)
            digest = ", ".join(f"0x{byte:02x}" for byte in identity[32:])
            model, version = identity[:16].rstrip(b"\0").decode(), identity[16:32].rstrip(b"\0").decode()
            args.o.write_text(f'#define TARGET_IDENTITY {{{json.dumps(model)}, {json.dumps(version)}, {{{digest}}}}}\n')
            return
        identity = profile_identity(args.profile) if args.profile else None
        blob = args.input.read_bytes()
        if args.action == "build":
            args.o.write_bytes(build(blob, args.kind, identity))
        elif args.action == "validate":
            validate(blob, args.kind, identity)
        else:
            elf_image(blob, firmware_loader=args.firmware_loader)
    except (OSError, ValueError, KeyError, struct.error) as exc:
        parser.exit(1, f"{args.input}: {exc}\n")


if __name__ == "__main__":
    main()
