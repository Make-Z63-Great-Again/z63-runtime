#!/usr/bin/env python3
"""Generate valid + mutated .zmod fixtures (in a temp dir) with plugins/tools/zmod_pack.py.

Writes <outdir>/<name>.zmod and <outdir>/manifest.txt with lines:
    name expected_c_err firmware_sha256_hex python_verdict(VALID|REJECTED)
The Python verdict comes from the reference validate_zmod(); the C test must agree with it.
"""

import sys
from pathlib import Path
sys.path[:0] = [str(Path(__file__).resolve().parents[1] / d) for d in ['plugins/tools']]

import hashlib
import struct

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "plugins/tools"))
import zmod_pack as zp  # noqa: E402

FW = "11" * 32
H_OFF = {"magic": (0, "8s"), "fmt": (8, "<H"), "hsize": (10, "<H"), "abi": (12, "<H"), "isa": (14, "<H"),
         "kind": (16, "<H"), "segc": (18, "<H"), "relc": (20, "<I"), "total": (88, "<I"), "image": (92, "<I"),
         "entry": (96, "<I"), "stack": (100, "<I")}
SEG_F = ["mem_off", "file_off", "file_sz", "mem_sz", "flags", "align"]
RX, RW, RO = 5, 3, 1


def base_blob(relocs=True):
    code = struct.pack("<I", 0xD65F03C0) + b"\x00" * 12
    data = struct.pack("<Q", 0) + b"\x00" * 8
    segs = [zp.SegmentSpec(0x0, code, 0x1000, RX), zp.SegmentSpec(0x1000, data, 0x2000, RW)]
    rel = [zp.RelocSpec(0x1000, 0x0)] if relocs else []
    return bytearray(zp.pack_zmod(target_fw_sha256_hex=FW, kind=zp.ZMOD_KIND_APP, abi_version=1, entry_offset=0,
                                  stack_size=16384, required_caps=3, segments=segs, relocs=rel))


def refresh(b):
    b[56:88] = hashlib.sha256(bytes(b[128:])).digest()


def seg_set(b, i, field, val):
    struct.pack_into("<I", b, 128 + 24 * i + 4 * SEG_F.index(field), val)


def reloc_set(b, i, field, val):
    segc = struct.unpack_from("<H", b, 18)[0]
    off = 128 + 24 * segc + 16 * i
    if field == "dest":
        struct.pack_into("<I", b, off, val)
    elif field == "type":
        struct.pack_into("<I", b, off + 4, val)
    else:
        struct.pack_into("<Q", b, off + 8, val)


def hset(b, name, val):
    off, fmt = H_OFF[name]
    struct.pack_into(fmt, b, off, val)


def cases():
    out = []

    def add(name, err, mut, refresh_sha=True, fw=FW, relocs=True, post=None):
        b = base_blob(relocs)
        mut(b)
        if refresh_sha:
            refresh(b)
        if post:
            b = post(b)
        out.append((name, err, fw, bytes(b)))

    add("valid", "OK", lambda b: None)
    add("valid_noreloc", "OK", lambda b: None, relocs=False)
    add("bad_magic", "MAGIC", lambda b: hset(b, "magic", b"Z63MODXX"))
    add("bad_format", "FORMAT_VERSION", lambda b: hset(b, "fmt", 2))
    add("bad_header_size", "HEADER_SIZE", lambda b: hset(b, "hsize", 64))
    add("abi_zero", "ABI", lambda b: hset(b, "abi", 0))
    add("abi_future", "ABI", lambda b: hset(b, "abi", 2))  # Both C and Python reject abi_version > 1
    add("bad_isa", "ISA", lambda b: hset(b, "isa", 2))
    add("bad_kind", "KIND", lambda b: hset(b, "kind", 3))
    add("segc_zero", "SEG_COUNT", lambda b: hset(b, "segc", 0))
    add("segc_five", "SEG_COUNT", lambda b: hset(b, "segc", 5))
    add("reloc_count_big", "RELOC_COUNT", lambda b: hset(b, "relc", 1025))
    add("reserved_nonzero", "RESERVED", lambda b: b.__setitem__(0x7F, 1), refresh_sha=False)
    add("total_size_wrong", "TOTAL_SIZE", lambda b: hset(b, "total", len(b) + 1), refresh_sha=False)
    add("trailing_junk", "TOTAL_SIZE", lambda b: None, post=lambda b: b + b"\x00")
    add("truncated", "TOTAL_SIZE", lambda b: None, post=lambda b: b[:-8])
    add("short_file", "TOO_SHORT", lambda b: None, post=lambda b: b[:100])
    add("image_zero", "IMAGE_SIZE", lambda b: hset(b, "image", 0))
    add("image_huge", "IMAGE_SIZE", lambda b: hset(b, "image", 8 * 1024 * 1024))
    add("image_unaligned", "IMAGE_ALIGN", lambda b: hset(b, "image", 0x3100))
    add("stack_small", "STACK_BOUNDS", lambda b: hset(b, "stack", 4096))
    add("stack_big", "STACK_BOUNDS", lambda b: hset(b, "stack", 512 * 1024))
    add("stack_unaligned", "STACK_ALIGN", lambda b: hset(b, "stack", 8192 + 16))
    add("fw_mismatch", "FW_MISMATCH", lambda b: None, fw="22" * 32)
    add("body_sha_bad", "BODY_SHA", lambda b: b.__setitem__(len(b) - 1, b[-1] ^ 0xFF), refresh_sha=False)
    add("reloc_count_trunc", "TABLES_TRUNC", lambda b: hset(b, "relc", 1024))
    add("seg_wx", "SEG_WX", lambda b: seg_set(b, 0, "flags", 7))
    add("seg_unreadable", "SEG_NOT_READABLE", lambda b: seg_set(b, 0, "flags", 4))
    add("seg_unknown_flag", "SEG_FLAGS", lambda b: seg_set(b, 0, "flags", 0x15))
    add("seg_align_small", "SEG_ALIGN", lambda b: seg_set(b, 0, "align", 2048))
    add("seg_align_nonpow2", "SEG_ALIGN", lambda b: seg_set(b, 0, "align", 6144))
    add("seg_mem_unaligned", "SEG_MEM_ALIGN", lambda b: seg_set(b, 1, "mem_off", 0x1800))
    add("seg_memsz_zero", "SEG_SIZES", lambda b: seg_set(b, 0, "mem_sz", 0))
    add("seg_file_gt_mem", "SEG_SIZES", lambda b: seg_set(b, 0, "file_sz", 0x2000))
    add("seg_exceeds_image", "SEG_IMAGE_BOUNDS", lambda b: seg_set(b, 1, "mem_sz", 0x10000))
    add("seg_mem_overlap", "SEG_MEM_OVERLAP", lambda b: seg_set(b, 0, "mem_sz", 0x2000))
    add("seg_file_in_tables", "SEG_FILE_BOUNDS", lambda b: seg_set(b, 0, "file_off", 128))
    add("seg_file_past_end", "SEG_FILE_BOUNDS", lambda b: seg_set(b, 1, "file_off", len(b) - 4))
    add("seg_file_overlap", "SEG_FILE_OVERLAP", lambda b: seg_set(b, 1, "file_off", struct.unpack_from("<I", b, 128 + 4)[0] + 4))
    add("entry_unaligned", "ENTRY_ALIGN", lambda b: hset(b, "entry", 2))
    add("entry_in_bss", "ENTRY_RANGE", lambda b: hset(b, "entry", 0x100))
    add("entry_last_word_ok", "OK", lambda b: hset(b, "entry", 12))
    add("entry_straddles_end", "ENTRY_RANGE", lambda b: hset(b, "entry", 16))
    add("entry_in_data", "ENTRY_RANGE", lambda b: hset(b, "entry", 0x1000))
    add("reloc_bad_type", "RELOC_TYPE", lambda b: reloc_set(b, 0, "type", 2))
    add("reloc_unaligned", "RELOC_ALIGN", lambda b: reloc_set(b, 0, "dest", 0x1004))
    add("reloc_in_ro", "RELOC_DEST", lambda b: reloc_set(b, 0, "dest", 0x0))
    add("reloc_in_bss", "RELOC_DEST", lambda b: reloc_set(b, 0, "dest", 0x1008 + 8))
    add("reloc_target_oob", "RELOC_TARGET", lambda b: reloc_set(b, 0, "target", 0x10000))
    add("reloc_target_huge", "RELOC_TARGET", lambda b: reloc_set(b, 0, "target", 1 << 40))
    return out


def main():
    outdir = Path(sys.argv[1])
    outdir.mkdir(parents=True, exist_ok=True)
    lines = []
    for name, err, fw, blob in cases():
        (outdir / f"{name}.zmod").write_bytes(blob)
        try:
            zp.validate_zmod(blob, expected_fw_sha256_hex=fw)
            verdict = "VALID"
        except zp.ZmodValidationError:
            verdict = "REJECTED"
        lines.append(f"{name} {err} {fw} {verdict}")
    (outdir / "manifest.txt").write_text("\n".join(lines) + "\n")
    print(f"generated {len(lines)} fixtures in {outdir}")


if __name__ == "__main__":
    main()
