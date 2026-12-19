from pathlib import Path
import os
import struct
import sys
import unittest
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
import card

BUILD = Path(os.environ.get('Z63_TEST_BUILD', ROOT/'build'))


class CardTests(unittest.TestCase):
    def test_fnb3(self):
        data = (BUILD/'dist/FENESTRA/BOOT.BIN').read_bytes()
        magic, header, size, entry, flags, crc = struct.unpack_from('<4s5I', data)
        self.assertEqual((magic, header, size, flags), (b'FNB3', 48, len(data)-48, 1))
        self.assertEqual(crc, zlib.crc32(data[24:], zlib.crc32(data[:20])))
        self.assertEqual(struct.unpack_from('<4s5I', data, 24), (b'FPI1', size, 0, 4096, size, 0))
        self.assertTrue(entry < size and entry % 4 == 0 and size % 4096 == 0)
        self.assertEqual(data, card.pack((BUILD/'obj/boot.elf').read_bytes()))

    def test_modules(self):
        files = {p.stem: p for p in (BUILD/'dist/modules').glob('*.zmod')}
        self.assertEqual(set(files), set(card.aliases()))
        target = card.profile_identity(ROOT/'configs/z6iii_c201.toml')
        for path in files.values():
            with self.subTest(module=path.stem):
                card.validate_zmod(path.read_bytes(), expected_fw_sha256_hex=target[32:].hex())

    def test_manifest(self):
        tree = BUILD/'card'
        aliases = card.aliases()
        self.assertFalse((tree/'NikonRuntime/RUNTIME.BIN').exists())
        lines = (tree/'NikonRuntime/autoload.txt').read_text().splitlines()
        expected = {Path(s).name for s in lines}
        self.assertEqual(expected, {p.name for p in (tree/'NikonRuntime/modules').glob('*.zmod')})
        self.assertTrue((tree/'NikonRuntime/ports/Z6III-C201.PORT').is_file())
        self.assertTrue((tree/'NikonRuntime/DATA/FONT/CN_EXT.HIF').is_file())
        for invalid in ([], ['unknown'], ['hello', 'hello']):
            with self.assertRaises(ValueError):
                card.stage(BUILD, invalid)
