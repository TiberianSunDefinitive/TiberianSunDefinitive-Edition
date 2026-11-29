import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import pickle, struct, sys
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
from mixread import tsid
index, store = pickle.load(open('index.pkl', 'rb'))
mixnames = '''LOCAL CACHE CONQUER ISOSNOW ISOTEMP SNOW TEMPERAT SOUNDS SOUNDS01 SPEECH01 SPEECH02 SIDEC01 SIDEC02 SIDENC01 SIDENC02
ECACHE01 ELOCAL01 ECONQUER E01VOX01 E01VOX02 ISOSNO01 ISOTEM01 ESNOW01 ETEMPE01 E01SC01 E01SC02 SNO01 TEM01 ISOSNOW01 ISOTEMP01
MAPS01 MAPS02 MAPS03 MULTI MOVIES01 MOVIES02 MOVIES03 SCORES SCORE01 SCORES01 GMENU EMENU SIDEC01 SIDEC02 TIBSUN PATCH EXPAND01
ISOSNOMD ISOTEMMD SNOWMD TEMPERMD SPEECH E01SCD01 E01SCD02 SIDECD01 SIDECD02 SOUND SOUNDS02 EVA EVA01 VOXEL VOXELS'''.split()
names = {tsid(n + '.MIX'): n + '.MIX' for n in mixnames}
for c in store:
    parts = c.split('/')
    print('/'.join(names.get(int(p, 16), p) if len(p) == 8 and all(ch in '0123456789ABCDEF' for ch in p) else p for p in parts), len(store[c]))
# unrecognized big entries in SIDECD01 / EXPAND01
for c in ['SIDECD01.MIX', 'EXPAND01.MIX', 'PATCH.MIX', 'E01SCD01.MIX']:
    for i, d in store[c].items() if True else []:
        pass
import os
for c in ['SIDECD01.MIX', 'EXPAND01.MIX', 'E01SCD01.MIX']:
    print('==', c)
    for i, (p, sz) in [(i, l[0]) for i, l in index.items() for x in l if x[0] == c for l in [[x]]]:
        print('%08X' % i, names.get(i, ''), sz, (store[c].get(i) or b'')[:12].hex())
