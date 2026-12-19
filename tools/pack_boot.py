"""Pack a relocation-free Z63RT image as a Loader ABI 3 PIE payload."""
from pathlib import Path
import struct
import sys
import zlib

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'runtime'))
from z63rt_image import align_page, elf_image


def pack(elf):
    entry, text, ro = elf_image(elf)
    image = text.ljust(align_page(len(text)), b'\0') + ro
    image = image.ljust(align_page(len(image)), b'\0')
    if len(image) + 4096 > 16 * 1024 * 1024:
        raise ValueError('PIE allocation exceeds loader limit')
    # No writable globals. Leave one zeroed RW/NX page after RX.
    head = struct.pack('<4s4I', b'FNB3', 48, len(image), entry, 1)
    body = struct.pack('<4s5I', b'FPI1', len(image), 0, 4096, len(image), 0) + image
    return head + struct.pack('<I', zlib.crc32(body, zlib.crc32(head))) + body


if __name__ == '__main__':
    Path(sys.argv[2]).write_bytes(pack(Path(sys.argv[1]).read_bytes()))
