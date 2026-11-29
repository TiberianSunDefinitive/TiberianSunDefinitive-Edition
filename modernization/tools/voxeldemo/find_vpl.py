"""Locate VOXELS.VPL (and other raw assets) in the extracted MIX index and write them to data/."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os, sys, pickle
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\graphics'))
from gcommon import tsid, MIXINI
HERE = os.path.dirname(os.path.abspath(__file__))
os.makedirs(os.path.join(HERE, 'data'), exist_ok=True)
index, store = pickle.load(open(os.path.join(MIXINI, 'index.pkl'), 'rb'))
for name in sys.argv[1:]:
    i = tsid(name)
    got = False
    for path, sz in index.get(i, []):
        d = store.get(path, {}).get(i)
        if d is not None:
            print(name, 'in', path, len(d))
            open(os.path.join(HERE, 'data', name), 'wb').write(d)
            got = True
            break
    if not got:
        print(name, 'NOT FOUND')
