"""fetch_missing -- pull the few files the earlier extraction mis-filed out of the MIX index (read-only) into full_set\_src.
REPAIR.VXL (Mobile Repair Vehicle voxel), M_EMP.HVA (Mobile EMP animation matrix), OBLIICON.SHP (Obelisk cameo)."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import os, sys, pickle, zlib
OUT = (_SUN_DEV.replace("/", "\\") + '\\modernization\\graphics\\_cameo_study\\render_own\\full_set\\_src')
os.makedirs(OUT, exist_ok=True)


def tsid(name):
    name = name.encode(); l = len(name); a = l >> 2 << 2
    if l & 3:
        name += bytes([l - a]); name += bytes([name[a]]) * (3 - (l & 3))
    return zlib.crc32(name) & 0xFFFFFFFF


index, store = pickle.load(open((_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\mix\\index.pkl'), 'rb'))
for nm in ('REPAIR.VXL', 'M_EMP.HVA', 'OBLIICON.SHP'):
    i = tsid(nm)
    for path, sz in index.get(i, []):
        d = store.get(path, {}).get(i)
        if d is not None:
            open(os.path.join(OUT, nm), 'wb').write(d); print(nm, path, len(d)); break
    else:
        print(nm, 'NOT FOUND')
