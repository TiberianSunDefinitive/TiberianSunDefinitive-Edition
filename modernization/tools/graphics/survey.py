import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import pickle, sys, struct, collections, os
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
from mixread import tsid
index, store = pickle.load(open((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\mix\\index.pkl'), 'rb'))
print('ids', len(index), 'archives', len(store))
k = next(iter(index)); print('sample index entry', k, index[k][:3])
for p in list(store)[:20]:
    print(' store', p, len(store[p]))

def kind(d):
    if len(d) < 8: return 'tiny'
    if d[:15] == b'Voxel Animation': return 'VXL'
    z, W, H, n = struct.unpack_from('<4H', d, 0)
    if z == 0 and 0 < W < 2000 and 0 < H < 2000 and 0 < n < 5000 and len(d) >= 8 + 24 * n:
        return 'SHP'
    if d[0] == 10 and d[1] == 5 and d[2] == 1: return 'PCX'
    if len(d) == 768 and max(d) <= 63: return 'PAL'
    if d[:4] == b'RIFF': return 'RIFF'
    if d[:2] == b'MZ': return 'EXE'
    return 'other'

c = collections.Counter(); ex = collections.defaultdict(list)
for i, lst in index.items():
    for path, sz in lst:
        d = store.get(path, {}).get(i)
        if d is None: continue
        kd = kind(d)
        c[kd] += 1
        if len(ex[kd]) < 3: ex[kd].append((hex(i), path, len(d)))
print(c)
for kd, v in ex.items(): print(kd, v)
