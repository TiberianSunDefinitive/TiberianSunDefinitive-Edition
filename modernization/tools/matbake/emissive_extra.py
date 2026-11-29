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
import os, sys, json, collections
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, '..', 'lightscan'))
sys.path.insert(0, os.path.join(HERE, '..', 'graphics'))
import numpy as np
import gcommon
import lampscan
import matbake
import ntcompress

EM_VALUE = 24      # of 31: 0.77, a little under a lamp sprite's own full value.
EM_MIN = 8         # The engine reads emissive from 8 up (Structure_Glow_Lamps), so lower values count as none.
MAT_STRUCTURE = 2
MAX_SHARE = 0.08   # A frame whose lamp pixels exceed this share of its opaque pixels is speckled art, not lamps: left alone.

game, out_dir = sys.argv[1], sys.argv[2]
report = sys.argv[3] if len(sys.argv) > 3 else None
gfx = os.path.join(game, 'modernization', 'graphics')
lampscan.UNIT = gcommon.pal_from_bytes(open(os.path.join(gfx, 'palettes', 'UNITTEM.PAL'), 'rb').read())

pack = matbake.read_pack(os.path.join(game, 'MatMaps', 'STRUCT.MATP'))
orig = matbake.read_pack(os.path.join(game, 'MatMaps', 'STRUCT.MATP'))
for _e in pack.values():
    _e['frames'] = [None if f is None else (f[0], f[1], f[2].copy()) for f in _e['frames']]
paths = {}
base = os.path.join(gfx, 'buildings')
for group in os.listdir(base):
    gd = os.path.join(base, group)
    for sub in os.listdir(gd) if os.path.isdir(gd) else []:
        mp = os.path.join(gd, sub, 'meta.json')
        if os.path.exists(mp):
            paths[sub.upper()] = os.path.join(gd, sub)

entries, rows = [], []
for name, e in sorted(pack.items()):
    stem = os.path.splitext(name)[0]
    sdir = paths.get(name.upper())
    added = {}
    already = 0
    if sdir is not None and not matbake.EM_NEVER.search(stem):
        meta = json.load(open(os.path.join(sdir, 'meta.json')))
        raw = [f for f in os.listdir(sdir) if f.upper().endswith('.SHP') and not f.lower().startswith('frame')]
        if raw:
            W, H, shp = gcommon.read_shp(open(os.path.join(sdir, raw[0]), 'rb').read())
            count = len(e['frames'])
            half = count // 2 if meta.get('shadow_second_half') else count
            for i in range(min(half, len(shp))):
                pf = e['frames'][i]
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
    import struct
    blob = bytearray()
    have = 0
    for pf in e['frames']:
        if pf is None:
            blob += struct.pack('<hhHH', 0, 0, 0, 0)
            continue
        fx, fy, arr = pf
        blob += struct.pack('<hhHH', fx, fy, arr.shape[1], arr.shape[0]) + np.ascontiguousarray(arr).tobytes()
        have += 1
    codec, comp = ntcompress.compress(bytes(blob))
    entries.append(dict(name=name, cat=e['cat'], W=e['W'], H=e['H'], frames=len(e['frames']), raw=len(blob), codec=codec, comp=comp))
    rows.append((name, sum(added.values()), len(added), already))

os.makedirs(out_dir, exist_ok=True)
matbake.write_pack(os.path.join(out_dir, 'STRUCT.MATP'), entries)
back = matbake.read_pack(os.path.join(out_dir, 'STRUCT.MATP'))
changed = 0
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
