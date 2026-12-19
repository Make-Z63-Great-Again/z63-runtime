
import sys
from pathlib import Path
sys.path[:0] = [str(Path(__file__).resolve().parents[1] / d) for d in ['plugins/tools']]

import glob
import shutil
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "plugins/tools"))

import elf_to_zmod as e2z  # noqa: E402
import zmod_pack as zp  # noqa: E402

DUMMY_FW_SHA = "11" * 32


def _find_tool(candidates):
    for pattern in candidates:
        if "/" in pattern:
            matches = sorted(glob.glob(pattern), reverse=True)
            for m in matches:
                if Path(m).is_file():
                    return m
        else:
            found = shutil.which(pattern)
            if found:
                return found
    return None


CLANG_AARCH64 = _find_tool(
    [
        "/opt/homebrew/opt/llvm/bin/clang",
        "/opt/homebrew/opt/llvm@*/bin/clang",
        "clang",
    ]
)
LD_LLD = _find_tool(
    [
        "/opt/homebrew/opt/lld/bin/ld.lld",
        "/opt/homebrew/opt/lld@*/bin/ld.lld",
        "/opt/homebrew/opt/llvm/bin/ld.lld",
        "/opt/homebrew/opt/llvm@*/bin/ld.lld",
        "ld.lld",
    ]
)


def _build_synthetic_elf(
    *,
    e_type: int = e2z.ET_DYN,
    e_machine: int = e2z.EM_AARCH64,
    e_entry: int = 0x0,
    rx_flags: int = e2z.PF_R | e2z.PF_X,
    relocs=(),
    undef_symbol_name: bytes = b"",
) -> bytes:
    """Build a minimal self-contained ELF64 image for positive and negative converter tests."""
    # Layout:
    # 0x0000..0x0040: ELF64 header (64B)
    # 0x0040..0x00B0: 2 x Phdr (112B)
    # 0x1000..0x1010: Segment 0 (RX code: AArch64 RET + padding, 16B)
    # 0x2000..0x2010: Segment 1 (RW data: 16B)
    # 0x3000..      : RELA table + DYNSYM + DYNSTR + Section Headers
    code = struct.pack("<I", 0xD65F03C0) + b"\x00" * 12
    data = b"\x00" * 16

    rela_bytes = bytearray()
    for r_offset, r_type, r_sym, r_addend in relocs:
        r_info = (r_sym << 32) | (r_type & 0xFFFFFFFF)
        rela_bytes.extend(struct.pack(e2z.RELA_FMT, r_offset, r_info, r_addend))

    dynstr = b"\x00"
    dynsym = bytearray(struct.pack(e2z.SYM_FMT, 0, 0, 0, 0, 0, 0))
    if undef_symbol_name:
        name_off = len(dynstr)
        dynstr += undef_symbol_name + b"\x00"
        # STB_GLOBAL (1 << 4) | STT_FUNC (2) = 0x12, st_shndx = SHN_UNDEF (0)
        dynsym.extend(struct.pack(e2z.SYM_FMT, name_off, 0x12, 0, e2z.SHN_UNDEF, 0, 0))

    rela_file_off = 0x3000
    dynsym_file_off = rela_file_off + len(rela_bytes)
    dynstr_file_off = dynsym_file_off + len(dynsym)
    shoff = zp._align_up(dynstr_file_off + len(dynstr), 8)

    # Sections: 0=NULL, 1=.rela.dyn, 2=.dynsym, 3=.dynstr
    shdrs = bytearray()
    shdrs.extend(struct.pack(e2z.SHDR_FMT, 0, e2z.SHT_NULL, 0, 0, 0, 0, 0, 0, 0, 0))
    shdrs.extend(
        struct.pack(
            e2z.SHDR_FMT,
            0,
            e2z.SHT_RELA,
            0,
            0,
            rela_file_off,
            len(rela_bytes),
            2,
            0,
            8,
            24,
        )
    )
    shdrs.extend(
        struct.pack(
            e2z.SHDR_FMT,
            0,
            e2z.SHT_DYNSYM,
            0,
            0,
            dynsym_file_off,
            len(dynsym),
            3,
            1,
            8,
            24,
        )
    )
    shdrs.extend(
        struct.pack(
            e2z.SHDR_FMT,
            0,
            e2z.SHT_STRTAB,
            0,
            0,
            dynstr_file_off,
            len(dynstr),
            0,
            0,
            1,
            0,
        )
    )

    phdr0 = struct.pack(
        e2z.PHDR_FMT,
        e2z.PT_LOAD,
        rx_flags,
        0x1000,
        0x0000,
        0x0000,
        len(code),
        0x1000,
        0x1000,
    )
    phdr1 = struct.pack(
        e2z.PHDR_FMT,
        e2z.PT_LOAD,
        e2z.PF_R | e2z.PF_W,
        0x2000,
        0x1000,
        0x1000,
        len(data),
        0x1000,
        0x1000,
    )

    e_ident = (
        e2z.ELF_MAGIC
        + bytes([e2z.ELFCLASS64, e2z.ELFDATA2LSB, e2z.EV_CURRENT])
        + b"\x00" * 9
    )
    ehdr = struct.pack(
        e2z.EHDR_FMT,
        e_ident,
        e_type,
        e_machine,
        e2z.EV_CURRENT,
        e_entry,
        64,  # e_phoff
        shoff,  # e_shoff
        0,
        64,  # e_ehsize
        56,  # e_phentsize
        2,  # e_phnum
        64,  # e_shentsize
        4,  # e_shnum
        0,  # e_shstrndx
    )

    img = bytearray(shoff + len(shdrs))
    img[0:64] = ehdr
    img[64 : 64 + 56] = phdr0
    img[64 + 56 : 64 + 112] = phdr1
    img[0x1000 : 0x1000 + len(code)] = code
    img[0x2000 : 0x2000 + len(data)] = data
    img[rela_file_off : rela_file_off + len(rela_bytes)] = rela_bytes
    img[dynsym_file_off : dynsym_file_off + len(dynsym)] = dynsym
    img[dynstr_file_off : dynstr_file_off + len(dynstr)] = dynstr
    img[shoff : shoff + len(shdrs)] = shdrs
    return bytes(img)


class TestElfToZmod(unittest.TestCase):
    def test_synthetic_valid_elf_with_relative_reloc(self):
        elf = _build_synthetic_elf(
            relocs=[(0x1000, e2z.R_AARCH64_RELATIVE, 0, 0x0000)],
        )
        zmod = e2z.convert_elf_to_zmod(
            elf,
            target_fw_sha256_hex=DUMMY_FW_SHA,
            entry_symbol=None,
        )
        info = zp.validate_zmod(zmod, expected_fw_sha256_hex=DUMMY_FW_SHA)
        self.assertEqual(info["status"], "VALID")
        self.assertEqual(info["reloc_count"], 1)
        self.assertEqual(len(info["segments"]), 2)

    def test_reject_wrong_machine_architecture(self):
        # EM_X86_64 = 62
        elf = _build_synthetic_elf(e_machine=62)
        with self.assertRaisesRegex(e2z.ElfConversionError, "unsupported machine architecture"):
            e2z.convert_elf_to_zmod(
                elf,
                target_fw_sha256_hex=DUMMY_FW_SHA,
                entry_symbol=None,
            )

    def test_reject_relocatable_et_rel_object(self):
        # ET_REL = 1
        elf = _build_synthetic_elf(e_type=1)
        with self.assertRaisesRegex(e2z.ElfConversionError, "unsupported ELF type"):
            e2z.convert_elf_to_zmod(
                elf,
                target_fw_sha256_hex=DUMMY_FW_SHA,
                entry_symbol=None,
            )

    def test_reject_wx_pt_load_segment(self):
        elf = _build_synthetic_elf(rx_flags=e2z.PF_R | e2z.PF_W | e2z.PF_X)
        with self.assertRaisesRegex(e2z.ElfConversionError, "W\\+X segment prohibited"):
            e2z.convert_elf_to_zmod(
                elf,
                target_fw_sha256_hex=DUMMY_FW_SHA,
                entry_symbol=None,
            )

    def test_reject_unsupported_relocation_type(self):
        # R_AARCH64_ABS64 = 257 (0x101)
        elf = _build_synthetic_elf(relocs=[(0x1000, 257, 0, 0x0000)])
        with self.assertRaisesRegex(e2z.ElfConversionError, "unsupported relocation type"):
            e2z.convert_elf_to_zmod(
                elf,
                target_fw_sha256_hex=DUMMY_FW_SHA,
                entry_symbol=None,
            )

    def test_reject_undefined_external_symbol(self):
        elf = _build_synthetic_elf(undef_symbol_name=b"external_printf")
        with self.assertRaisesRegex(e2z.ElfConversionError, "undefined external symbol"):
            e2z.convert_elf_to_zmod(
                elf,
                target_fw_sha256_hex=DUMMY_FW_SHA,
                entry_symbol=None,
            )

    def test_reject_missing_or_invalid_entry_point(self):
        # Entry point pointing into non-executable RW segment (0x1000)
        elf = _build_synthetic_elf(e_entry=0x1000)
        with self.assertRaisesRegex(e2z.ElfConversionError, "entry point"):
            e2z.convert_elf_to_zmod(
                elf,
                target_fw_sha256_hex=DUMMY_FW_SHA,
                entry_symbol=None,
            )

    @unittest.skipUnless(
        CLANG_AARCH64 and LD_LLD,
        "AArch64 clang and ld.lld required for end-to-end ELF build test",
    )
    def test_real_aarch64_hello_elf_to_zmod_and_c_validation(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmpdir = Path(tmp)
            hello_o = tmpdir / "hello.o"
            hello_elf = tmpdir / "hello.elf"
            hello_zmod = tmpdir / "hello.zmod"

            subprocess.run(
                [
                    CLANG_AARCH64,
                    "--target=aarch64-none-elf",
                    "-std=c11",
                    "-Wall",
                    "-Wextra",
                    "-Werror",
                    "-Wpedantic",
                    "-O2",
                    "-fPIE",
                    "-ffreestanding",
                    "-fno-common",
                    f"-I{ROOT / 'include'}",
                    "-c",
                    str(ROOT / "tests/zmod_fixture.c"),
                    "-o",
                    str(hello_o),
                ],
                check=True,
            )
            subprocess.run(
                [
                    LD_LLD,
                    "-pie",
                    "-z",
                    "max-page-size=4096",
                    "--no-undefined",
                    "-T",
                    str(ROOT / "plugins/module.ld"),
                    str(hello_o),
                    "-o",
                    str(hello_elf),
                ],
                check=True,
            )

            rc = e2z.main(
                [
                    str(hello_elf),
                    "-o",
                    str(hello_zmod),
                    "--target-fw-sha256",
                    DUMMY_FW_SHA,
                    "--kind",
                    "app",
                    "--caps",
                    hex(zp.ZMOD_CAP_LOG),
                ]
            )
            self.assertEqual(rc, 0)
            self.assertTrue(hello_zmod.is_file())

            # 1. Python zmod_pack.py validation
            blob = hello_zmod.read_bytes()
            report = zp.validate_zmod(blob, expected_fw_sha256_hex=DUMMY_FW_SHA)
            self.assertEqual(report["status"], "VALID")
            self.assertEqual(report["abi_version"], 1)
            self.assertEqual(report["kind"], "APP")
            self.assertGreaterEqual(report["reloc_count"], 1)

            # 2. C runtime/zmod_loader.c validation + load + relocation verification
            c_validator = tmpdir / "c_validator"
            core_srcs = [str(p) for p in (ROOT / "runtime").glob("*.c") if p.name != "entry.c"]
            subprocess.run(
                [
                    "cc",
                    "-std=c11",
                    "-Wall",
                    "-Wextra",
                    "-Werror",
                    "-Wpedantic",
                    f"-I{ROOT / 'include'}",
                    f"-I{ROOT / 'runtime'}",
                    str(ROOT / "tests/test_runtime_core.c"),
                    str(ROOT / "tests/zmod_fixture.c"),
                    *core_srcs,
                    "-o",
                    str(c_validator),
                ],
                check=True,
            )
            c_res = subprocess.run(
                [str(c_validator), "--validate", str(hello_zmod), DUMMY_FW_SHA],
                capture_output=True,
                text=True,
                check=True,
            )
            self.assertIn("C_VALID", c_res.stdout)
            self.assertIn(f"relocs={report['reloc_count']}", c_res.stdout)


if __name__ == "__main__":
    unittest.main()
