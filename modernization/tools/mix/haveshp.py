import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import pickle, sys
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
from mixread import tsid
index, store = pickle.load(open('index.pkl', 'rb'))
for n in sys.argv[1:]:
    i = tsid(n.upper())
    print(n, index.get(i, 'ABSENT'))
