import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import pickle, sys, os
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
from mixread import tsid
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'raw')
os.makedirs(OUT, exist_ok=True)
index, store = pickle.load(open((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\mix\\index.pkl'), 'rb'))
for n in sys.argv[1:]:
    i = tsid(n.upper())
    locs = index.get(i)
    if not locs:
        print(n, 'ABSENT'); continue
    got = None
    for path, sz in locs:
        d = store.get(path, {}).get(i)
        if d is not None: got = (path, d)
    if got is None:
        print(n, 'not stored', locs); continue
    open(os.path.join(OUT, n.upper()), 'wb').write(got[1])
    print(n, got[0], len(got[1]), 'all:', locs)

