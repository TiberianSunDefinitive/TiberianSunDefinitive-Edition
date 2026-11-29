"""have.py NAME... : report MIX presence of files; --get copies them into batch12/raw."""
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
index, store = pickle.load(open((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\mix\\index.pkl'), 'rb'))
get = '--get' in sys.argv
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'raw')
os.makedirs(OUT, exist_ok=True)
for n in [a for a in sys.argv[1:] if a != '--get']:
    i = tsid(n.upper())
    locs = index.get(i)
    loose = os.path.exists(os.path.join(r'C:\Westwood\SUN', n))
    print(n, 'MIX:', locs if locs else 'ABSENT', '| loose:', loose)
    if get and locs:
        for path, sz in locs:
            d = store.get(path, {}).get(i)
            if d is not None:
                open(os.path.join(OUT, n.upper()), 'wb').write(d)
