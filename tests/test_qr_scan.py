"""Synthetic QR V1–6 / every ECC+mode fixtures, no Python QR dependency.

Matrices generated with python-qrcode 8.2 (standard ISO encoding); only the
synthetic bits are stored, not a second implementation of the C decoder.
"""
import ctypes
import json
import os
from pathlib import Path
import random
import subprocess
import sys
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
SOURCES = [ROOT / 'plugins/qr_scan' / p for p in
           ('qr_scan.c', 'quirc/identify.c', 'quirc/decode.c', 'quirc/version_db.c')]


def raster(case, scale=4, dark=0, light=255, damaged=False):
    rows = case['rows']
    n = len(rows)
    grid = [[c == '1' for c in row] for row in rows]
    if damaged:
        # Separate codeword bits, away from finder/timing/format patterns.
        for x, y in [(n-1,n-1), (n-3,n-4)]:
            grid[y][x] = not grid[y][x]
    w = (n+8)*scale
    out = bytearray([light])*(w*w)
    for y in range(n):
        for x in range(n):
            if grid[y][x]:
                for j in range(scale):
                    off = ((y+4)*scale+j)*w+(x+4)*scale
                    out[off:off+scale] = bytes([dark])*scale
    return out, w


class QRScanTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        build = Path(os.environ.get('Z63_TEST_BUILD', '/tmp/z63_qr_scan/host'))
        build.mkdir(parents=True, exist_ok=True)
        cls.tmp = tempfile.TemporaryDirectory(prefix='qr-test-', dir=build)
        lib = Path(cls.tmp.name)/'qr.dylib'
        subprocess.run([os.environ.get('CC', 'cc'), '-std=c11', '-shared', '-fPIC', '-O2',
                        '-fno-math-errno', '-I'+str(ROOT/'include'), *map(str,SOURCES),
                        '-o', str(lib)], check=True)
        cls.lib = ctypes.CDLL(str(lib))
        cls.decode = cls.lib.qr_scan_decode
        cls.decode.argtypes = [ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint32,
                               ctypes.c_void_p, ctypes.c_size_t]
        cls.decode.restype = ctypes.c_int
        cls.cases = json.loads((ROOT/'tests/qr_fixtures.json').read_text())

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def read(self, pixels, w, h=None, cap=512):
        buf = ctypes.create_string_buffer(bytes(pixels))
        out = ctypes.create_string_buffer(cap)
        ok = self.decode(buf, w, w if h is None else h, out, cap)
        return ok, out.value.decode('ascii')

    def test_wifi_qr_field_order_and_escaping(self):
        from itertools import permutations

        class Profile(ctypes.Structure):
            _fields_ = [('auth', ctypes.c_uint8), ('hidden', ctypes.c_uint8),
                        ('ssid', ctypes.c_char * 33), ('password', ctypes.c_char * 65)]

        parse = self.lib.qr_wifi_parse
        parse.argtypes = [ctypes.c_char_p, ctypes.POINTER(Profile)]
        parse.restype = ctypes.c_int
        profile = Profile()
        fields = (b'T:WPA', rb'S:My\;Wi\:Fi', rb'P:1234\,56\\78', b'H:true')
        for order in permutations(fields):
            payload = b'WIFI:' + b';'.join(order) + b';;'
            self.assertEqual(parse(payload, ctypes.byref(profile)), 1)
            self.assertEqual((profile.auth, profile.hidden), (1, 1))
            self.assertEqual(profile.ssid, b'My;Wi:Fi')
            self.assertEqual(profile.password, b'1234,56\\78')

    def test_aarch64_module_and_dual_validation(self):
        import tomllib
        build=Path(os.environ.get('Z63_TEST_BUILD',ROOT/'build'))
        sha=tomllib.loads((ROOT/'configs/z6iii_c201.toml').read_text())['target']['eg_sha256']
        subprocess.run(['make',f'BUILD={build}',str(build/'dist/modules/qr_scan.zmod'),str(build/'test_runtime_core')],cwd=ROOT,check=True,stdout=subprocess.DEVNULL)
        report=json.loads(subprocess.check_output([sys.executable,'-B','plugins/tools/zmod_pack.py','validate',str(build/'dist/modules/qr_scan.zmod'),'--expected-fw-sha256',sha],cwd=ROOT,text=True))
        self.assertEqual(report['required_caps'],'0x72')
        self.assertLessEqual(report['loaded_image_size'],65536)
        output=subprocess.check_output([str(build.resolve()/'test_runtime_core'),'--validate',str(build/'dist/modules/qr_scan.zmod'),sha],cwd=ROOT,text=True)
        self.assertIn('C_VALID',output)

    def test_versions_ecc_modes_scales_contrast_and_correction(self):
        for case in self.cases:
            for scale, dark, light, damage in [(3,0,255,False),(4,70,160,False),(4,0,255,True)]:
                with self.subTest(v=case['version'],ecc=case['ecc'],mode=case['mode'],scale=scale,damage=damage):
                    pixels,w = raster(case,scale,dark,light,damage)
                    self.assertEqual(self.read(pixels,w),(1,case['text']))

    def test_rotation_and_perspective(self):
        for case in self.cases[::3]:
            src,w = raster(case)
            # A mild projective warp into 240x240; preserves a quiet zone.
            dest=bytearray([255])*(240*240)
            for y in range(240):
                for x in range(240):
                    den=1+0.0006*y
                    sx=int((x-12-0.08*y)*den)
                    sy=int((y-12)*den)
                    if 0<=sx<w and 0<=sy<w:dest[y*240+x]=src[sy*w+sx]
            with self.subTest(version=case['version'],ecc=case['ecc']):
                self.assertEqual(self.read(dest,240),(1,case['text']))
            rotated=bytearray(src[(w-1-x)*w+y] for y in range(w) for x in range(w))
            self.assertEqual(self.read(rotated,w),(1,case['text']))

    def test_noise_bars_and_bounds(self):
        rng=random.Random(63)
        for img in [bytearray([127])*57600,
                    bytearray((x//30)*31 for y in range(240) for x in range(240)),
                    bytearray(rng.randrange(256) for _ in range(57600))]:
            self.assertEqual(self.read(img,240)[0],0)
        self.assertEqual(self.decode(None,320,240,None,0),0)
        self.assertEqual(self.read(b'\0',481,360)[0],0)
        pixels,w=raster(self.cases[0]);self.assertEqual(self.read(pixels,w,cap=5),(1,'0123'))

    def test_host_lifecycle_and_positive_rendering(self):
        paths=[]
        for value in ('HELLO Z6III QR', self.cases[0]['text']):
            case=next(c for c in self.cases if c['text']==value)
            src,w=raster(case,6)
            img=bytearray([255])*57600
            for y in range(w):img[y*240:y*240+w]=src[y*w:(y+1)*w]
            path=Path(self.tmp.name)/f'fixture{len(paths)}.gray'
            path.write_bytes(img)
            paths.append(path)
        exe=Path(self.tmp.name)/'host'
        subprocess.run(['cc','-std=c11','-I'+str(ROOT/'include'),'-I'+str(ROOT/'plugins/qr_scan'),
                        '-fno-math-errno',str(ROOT/'tests/test_qr_scan_host.c'),*map(str,SOURCES),
                        '-o',str(exe)],check=True)
        subprocess.run([str(exe),*map(str,paths)],check=True)
