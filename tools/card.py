"""Assemble a fresh local card tree with a specific module set."""
from pathlib import Path
import re
import shutil
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT/'runtime'), str(ROOT/'plugins/tools')]
from z63rt_image import validate, profile_identity
from zmod_pack import validate_zmod
from pack_boot import pack


def aliases():
    names = {}
    for line in (ROOT/'configs/modules.def').read_text().splitlines():
        match = re.fullmatch(r'MODULE\(([a-z0-9_]+), ([A-Z0-9]{1,8})\)', line)
        if not match or match[1] in names or match[2] in names.values():
            raise ValueError('invalid or duplicate module alias: ' + line)
        names[match[1]] = match[2]
    return names


def stage(build, modules):
    names = aliases()
    if not modules or len(set(modules)) != len(modules) or set(modules)-names.keys():
        raise ValueError('select distinct modules listed in configs/modules.def')
    dist = build/'dist'
    identity = profile_identity(ROOT/'configs/z6iii_c201.toml')
    boot = (dist/'FENESTRA/BOOT.BIN').read_bytes()
    if boot != pack((build/'obj/boot.elf').read_bytes()):
        raise ValueError('BOOT differs from linked image')
    port = (dist/'ports/z6iii-c201.port').read_bytes()
    validate(port, 'port', identity)
    if len(port) > 131072:
        raise ValueError('Port too large')
    with tempfile.TemporaryDirectory(dir=build) as temp:
        tree = Path(temp)/'card'
        rt = tree/'NikonRuntime'
        (tree/'FENESTRA').mkdir(parents=True)
        (rt/'modules').mkdir(parents=True)
        font = ROOT/'resources/font/CN_EXT.HIF'
        if not font.is_file():
            raise ValueError('missing resources/font/CN_EXT.HIF')
        hajimi = ROOT/'resources/audio/HAJIMI.WAV'
        if not hajimi.is_file():
            raise ValueError('missing resources/audio/HAJIMI.WAV')
        (rt/'DATA/FONT').mkdir(parents=True)
        shutil.copyfile(font, rt/'DATA/FONT/CN_EXT.HIF')
        (rt/'DATA/shutter_sound').mkdir(parents=True)
        shutil.copyfile(hajimi, rt/'DATA/shutter_sound/HAJIMI.WAV')
        (tree/'FENESTRA/BOOT.BIN').write_bytes(boot)
        (rt/'ports').mkdir(parents=True)
        (rt/'ports/Z6III-C201.PORT').write_bytes(port)
        for name in modules:
            data = (dist/'modules'/(name+'.zmod')).read_bytes()
            validate_zmod(data, expected_fw_sha256_hex=identity[32:].hex())
            if len(data) > 131072:
                raise ValueError('module exceeds staging buffer')
            (rt/'modules'/(name+'.zmod')).write_bytes(data)
        (rt/'autoload.txt').write_bytes(''.join('modules/'+n+'.zmod\n' for n in modules).encode())
        index_lines = []
        for item in sorted(rt.rglob('*')):
            if not item.is_file() or item.name == 'diridx.txt':
                continue
            rel = item.relative_to(rt).as_posix().lower()
            index_lines.append(f'{rel}\t{item.stat().st_size}\n')
        (rt/'diridx.txt').write_text(''.join(index_lines))
        (rt/'TRACE.ON').touch()
        dest = build/'card'
        if dest.exists():
            if dest.is_symlink() or not (dest/'FENESTRA/BOOT.BIN').is_file():
                raise ValueError('unexpected card staging directory')
            dest.rename(Path(temp)/'previous')
        tree.rename(dest)
    export = ROOT/'card_file'
    export.mkdir(parents=True, exist_ok=True)
    shutil.copytree(dest, export, dirs_exist_ok=True)
    print('Card:', dest, 'Modules:', ', '.join(modules))
    print('Card export:', export)


if __name__ == '__main__':
    stage(Path(sys.argv[1]), sys.argv[2:])
