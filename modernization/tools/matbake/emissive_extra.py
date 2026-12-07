# Adds emissive to the lit windows, lamps and glowing parts of structure bodies that the baked pack leaves dark.
#
# matbake.py keeps at most 5 percent of a large frame's pixels as emissive, scaled by contrast against the neighbourhood, so a
# palette-lit lamp or window on a big sprite can be dropped (docs/gpu_material_maps.md section 13.1). This pass reads the same
# lit pixels the engine's lamp scan reads (tools/lightscan/lampscan.py, the port of code/structlights.cpp: near white or a
# strong colour, in a small patch, brighter than the art around it) and raises the emissive of those pixels to EM_VALUE where
# the pack holds less than EM_MIN. Only the emissive bits of structure texels change; normals, AO, spec and ids stay.
# Output is a new STRUCT.MATP in a staging folder; nothing is installed (copy it over MatMaps\STRUCT.MATP after the owner
# agrees, keeping MatMaps_backup_before_emissive as the earlier backup).
# Usage: py -I emissive_extra.py <game dir> <out dir> [report.md]
# add_lamp_emissive is the pass itself, for a tool that bakes further structure art (bake_structure_extras.py).
import os, sys, json, glob, struct, types
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'lightscan'))
sys.path.insert(0, os.path.join(HERE, '..', 'graphics'))
sys.path.insert(0, os.path.join(HERE, '..'))
try:
    import Crypto.Cipher.Blowfish  # noqa: F401
except ImportError:
    _c = types.ModuleType('Crypto')
    _cc = types.ModuleType('Crypto.Cipher')
    _cb = types.ModuleType('Crypto.Cipher.Blowfish')
    _cc.Blowfish = _cb
    _c.Cipher = _cc
    sys.modules.setdefault('Crypto', _c)
    sys.modules.setdefault('Crypto.Cipher', _cc)
    sys.modules.setdefault('Crypto.Cipher.Blowfish', _cb)
from sunpaths import DEV as _DEV
import numpy as np
import gcommon
import lampscan
import matbake
import ntcompress

EM_VALUE = 24      # of 31: 0.77, a little under a lamp sprite's own full value.
EM_MIN = 8         # The engine reads emissive from 8 up (Structure_Glow_Lamps), so lower values count as none.
MAT_STRUCTURE = 2
MAX_SHARE = 0.08   # A frame whose lamp pixels exceed this share of its opaque pixels is speckled art, not lamps: left alone.


def add_lamp_emissive(frames, shp, half):
    """Raises the emissive of the lamp pixels of one entry's frames (read_pack layout, arrays writable) in place.
    shp: the SHP's frames (gcommon.read_shp); half: frames before the shadow half. Returns ({frame: pixels added}, already)."""
    added = {}
    already = 0
    for i in range(min(half, len(shp))):
        pf = frames[i]
        if pf is None:
            continue
        fx, fy, arr = pf
        sf = shp[i]
        if (fx, fy, arr.shape[1], arr.shape[0]) != (sf['x'], sf['y'], sf['w'], sf['h']):
            continue
        opaque = sum(1 for p in sf['pix'] if p)
        lamps = lampscan.scan(sf, False, 0)
        if sum(len(l[6]) for l in lamps) > MAX_SHARE * opaque:
            continue
        for lamp in lamps:
            for a in lamp[6]:
                y, x = divmod(a, sf['w'])
                t = arr[y, x, 3]
                if (t >> 5) != MAT_STRUCTURE:
                    continue
                if (t & 31) >= EM_MIN:
                    already += 1
                else:
                    arr[y, x, 3] = (int(t) & 0xE0) | EM_VALUE
                    added[i] = added.get(i, 0) + 1
    return added, already


def encode_entry(name, e):
    """One pack entry (matbake.write_pack layout) from read_pack frames."""
    blob = bytearray()
    for pf in e['frames']:
        if pf is None:
            blob += struct.pack('<hhHH', 0, 0, 0, 0)
            continue
        fx, fy, arr = pf
        blob += struct.pack('<hhHH', fx, fy, arr.shape[1], arr.shape[0]) + np.ascontiguousarray(arr).tobytes()
    codec, comp = ntcompress.compress(bytes(blob))
    return dict(name=name, cat=e['cat'], W=e['W'], H=e['H'], frames=len(e['frames']), raw=len(blob), codec=codec, comp=comp)


def main():
    game, out_dir = sys.argv[1], sys.argv[2]
    report = sys.argv[3] if len(sys.argv) > 3 else None
    gfx = os.path.join(game, 'modernization', 'graphics')
    if not os.path.isdir(gfx):
        gfx = os.path.join(_DEV, 'modernization', 'graphics')     # After the cleanup the export lives under the dev folder.
    lampscan.UNIT = gcommon.pal_from_bytes(open(os.path.join(gfx, 'palettes', 'UNITTEM.PAL'), 'rb').read())

    pack = matbake.read_pack(os.path.join(game, 'MatMaps', 'STRUCT.MATP'))
    orig = matbake.read_pack(os.path.join(game, 'MatMaps', 'STRUCT.MATP'))
    for _e in pack.values():
        _e['frames'] = [None if f is None else (f[0], f[1], f[2].copy()) for f in _e['frames']]
    paths = {}
    for subroot in ('other_shp', 'anims', 'buildings'):
        base = os.path.join(gfx, subroot)
        if not os.path.isdir(base):
            continue
        for group in os.listdir(base):
            gd = os.path.join(base, group)
            for sub in os.listdir(gd) if os.path.isdir(gd) else []:
                mp = os.path.join(gd, sub, 'meta.json')
                if os.path.exists(mp):
                    paths[sub.upper()] = dict(dir=os.path.join(gd, sub))
    game_src = os.path.join(_DEV, 'game-src')
    for folder in ('SUNFIRST', 'PCACHE'):
        for p in glob.glob(os.path.join(game_src, folder, '*.SHP')):
            paths[os.path.basename(p).upper()] = dict(path=p)

    entries, rows = [], []
    for name, e in sorted(pack.items()):
        stem = os.path.splitext(name)[0]
        info = paths.get(name.upper())
        added = {}
        already = 0
        if info is not None and not matbake.EM_NEVER.search(stem):
            if 'path' in info:
                raw_bytes = open(info['path'], 'rb').read()
                meta = {}
            else:
                sdir = info['dir']
                meta = json.load(open(os.path.join(sdir, 'meta.json')))
                raw = [f for f in os.listdir(sdir) if f.upper().endswith('.SHP') and not f.lower().startswith('frame')]
                raw_bytes = open(os.path.join(sdir, raw[0]), 'rb').read() if raw else None
            if raw_bytes is not None:
                W, H, shp = gcommon.read_shp(raw_bytes)
                count = len(e['frames'])
                half = count // 2 if meta.get('shadow_second_half', True) else count
                added, already = add_lamp_emissive(e['frames'], shp, half)
        entries.append(encode_entry(name, e))
        rows.append((name, sum(added.values()), len(added), already))

    os.makedirs(out_dir, exist_ok=True)
    matbake.write_pack(os.path.join(out_dir, 'STRUCT.MATP'), entries)
    back = matbake.read_pack(os.path.join(out_dir, 'STRUCT.MATP'))
    for name, e in pack.items():
        for f0, f1, fo in zip(e['frames'], back[name]['frames'], orig[name]['frames']):
            if f0 is not None:
                assert np.array_equal(f0[2], f1[2])
                keep = (f1[2][..., :3] == fo[2][..., :3]).all() and ((f1[2][..., 3] & 0xE0) == (fo[2][..., 3] & 0xE0)).all()
                assert keep, name
    print('wrote', os.path.join(out_dir, 'STRUCT.MATP'), '; entries', len(entries), '; read back equal')
    tot = sum(r[1] for r in rows)
    print('pixels added', tot, 'in', sum(1 for r in rows if r[1]), 'SHPs')
    if report:
        with open(report, 'w', encoding='utf-8') as f:
            f.write('| SHP | emissive pixels added | frames | lamp pixels already emissive |\n|---|---|---|---|\n')
            for r in rows:
                if r[1]:
                    f.write(f'| {r[0]} | {r[1]} | {r[2]} | {r[3]} |\n')


if __name__ == '__main__':
    main()
