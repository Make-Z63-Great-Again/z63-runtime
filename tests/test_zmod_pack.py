
import sys
from pathlib import Path
sys.path[:0] = [str(Path(__file__).resolve().parents[1] / d) for d in ['plugins/tools']]

import struct
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "plugins/tools"))

import zmod_pack as zp  # noqa: E402


DUMMY_FW_SHA = "11" * 32


class TestZmodPackAndValidate(unittest.TestCase):
    def _valid_segments(self):
        # Single RET instruction (AArch64 0xD65F03C0) in RX segment, plus RW data+BSS
        code = struct.pack("<I", 0xD65F03C0) + b"\x00" * 12
        data = struct.pack("<Q", 0) + b"\x00" * 8
        return [
            zp.SegmentSpec(mem_offset=0x0000, data=code, mem_size=0x1000, flags=zp.ZMOD_SEG_R | zp.ZMOD_SEG_X),
            zp.SegmentSpec(mem_offset=0x1000, data=data, mem_size=0x2000, flags=zp.ZMOD_SEG_R | zp.ZMOD_SEG_W),
        ]

    def test_valid_pack_and_validate(self):
        blob = zp.pack_zmod(
            target_fw_sha256_hex=DUMMY_FW_SHA,
            kind=zp.ZMOD_KIND_APP,
            abi_version=1,
            entry_offset=0,
            stack_size=16384,
            required_caps=0x3,
            segments=self._valid_segments(),
            relocs=[zp.RelocSpec(dest_offset=0x1000, target_offset=0x0000)],
        )
        info = zp.validate_zmod(blob, expected_fw_sha256_hex=DUMMY_FW_SHA)
        self.assertEqual(info["status"], "VALID")
        self.assertEqual(info["kind"], "APP")
        self.assertEqual(info["reloc_count"], 1)

    def test_reject_wx_segment(self):
        bad_seg = [
            zp.SegmentSpec(
                mem_offset=0,
                data=b"\x00" * 16,
                mem_size=0x1000,
                flags=zp.ZMOD_SEG_R | zp.ZMOD_SEG_W | zp.ZMOD_SEG_X,
            )
        ]
        with self.assertRaisesRegex(zp.ZmodValidationError, "W\\+X prohibited"):
            zp.pack_zmod(
                target_fw_sha256_hex=DUMMY_FW_SHA,
                kind=zp.ZMOD_KIND_APP,
                abi_version=1,
                entry_offset=0,
                stack_size=16384,
                required_caps=0,
                segments=bad_seg,
            )

    def test_reject_overlapping_memory_segments(self):
        segs = [
            zp.SegmentSpec(mem_offset=0x0000, data=b"\x00" * 16, mem_size=0x2000, flags=zp.ZMOD_SEG_R | zp.ZMOD_SEG_X),
            zp.SegmentSpec(mem_offset=0x1000, data=b"\x00" * 16, mem_size=0x1000, flags=zp.ZMOD_SEG_R | zp.ZMOD_SEG_W),
        ]
        with self.assertRaisesRegex(zp.ZmodValidationError, "memory overlap"):
            zp.pack_zmod(
                target_fw_sha256_hex=DUMMY_FW_SHA,
                kind=zp.ZMOD_KIND_APP,
                abi_version=1,
                entry_offset=0,
                stack_size=16384,
                required_caps=0,
                segments=segs,
            )

    def test_reject_entry_in_non_executable_segment(self):
        with self.assertRaisesRegex(zp.ZmodValidationError, "entry_offset"):
            zp.pack_zmod(
                target_fw_sha256_hex=DUMMY_FW_SHA,
                kind=zp.ZMOD_KIND_APP,
                abi_version=1,
                entry_offset=0x1000,
                stack_size=16384,
                required_caps=0,
                segments=self._valid_segments(),
            )

    def test_reject_entry_in_bss_tail(self):
        with self.assertRaisesRegex(zp.ZmodValidationError, "entry_offset"):
            zp.pack_zmod(
                target_fw_sha256_hex=DUMMY_FW_SHA,
                kind=zp.ZMOD_KIND_APP,
                abi_version=1,
                entry_offset=0x0100,  # beyond 16-byte file_size of segment 0
                stack_size=16384,
                required_caps=0,
                segments=self._valid_segments(),
            )

    def test_reject_corrupted_body_sha256(self):
        blob = bytearray(
            zp.pack_zmod(
                target_fw_sha256_hex=DUMMY_FW_SHA,
                kind=zp.ZMOD_KIND_EXT,
                abi_version=1,
                entry_offset=0,
                stack_size=16384,
                required_caps=0,
                segments=self._valid_segments(),
            )
        )
        blob[-1] ^= 0xFF
        with self.assertRaisesRegex(zp.ZmodValidationError, "body_sha256 mismatch"):
            zp.validate_zmod(bytes(blob))

    def test_reject_nonzero_reserved_bytes(self):
        blob = bytearray(
            zp.pack_zmod(
                target_fw_sha256_hex=DUMMY_FW_SHA,
                kind=zp.ZMOD_KIND_APP,
                abi_version=1,
                entry_offset=0,
                stack_size=16384,
                required_caps=0,
                segments=self._valid_segments(),
            )
        )
        blob[0x7F] = 1
        with self.assertRaisesRegex(zp.ZmodValidationError, "reserved"):
            zp.validate_zmod(bytes(blob))

    def test_reject_reloc_into_readonly_segment(self):
        with self.assertRaisesRegex(zp.ZmodValidationError, "writable"):
            zp.pack_zmod(
                target_fw_sha256_hex=DUMMY_FW_SHA,
                kind=zp.ZMOD_KIND_APP,
                abi_version=1,
                entry_offset=0,
                stack_size=16384,
                required_caps=0,
                segments=self._valid_segments(),
                relocs=[zp.RelocSpec(dest_offset=0x0000, target_offset=0x1000)],
            )

    def test_reject_wrong_expected_fw_sha(self):
        blob = zp.pack_zmod(
            target_fw_sha256_hex=DUMMY_FW_SHA,
            kind=zp.ZMOD_KIND_APP,
            abi_version=1,
            entry_offset=0,
            stack_size=16384,
            required_caps=0,
            segments=self._valid_segments(),
        )
        with self.assertRaisesRegex(zp.ZmodValidationError, "target_fw_sha256 mismatch"):
            zp.validate_zmod(blob, expected_fw_sha256_hex="22" * 32)

    def test_reject_future_abi_version_by_default(self):
        with self.assertRaisesRegex(zp.ZmodValidationError, "invalid abi_version 2"):
            zp.pack_zmod(
                target_fw_sha256_hex=DUMMY_FW_SHA,
                kind=zp.ZMOD_KIND_APP,
                abi_version=2,
                entry_offset=0,
                stack_size=16384,
                required_caps=0,
                segments=self._valid_segments(),
            )
        # Verify validate_zmod allows overriding max_abi_version when explicitly requested
        blob = bytearray(
            zp.pack_zmod(
                target_fw_sha256_hex=DUMMY_FW_SHA,
                kind=zp.ZMOD_KIND_APP,
                abi_version=1,
                entry_offset=0,
                stack_size=16384,
                required_caps=0,
                segments=self._valid_segments(),
            )
        )
        struct.pack_into("<H", blob, 12, 2)
        with self.assertRaisesRegex(zp.ZmodValidationError, "invalid abi_version 2"):
            zp.validate_zmod(bytes(blob))
        info = zp.validate_zmod(bytes(blob), max_abi_version=2)
        self.assertEqual(info["abi_version"], 2)


if __name__ == "__main__":
    unittest.main()
