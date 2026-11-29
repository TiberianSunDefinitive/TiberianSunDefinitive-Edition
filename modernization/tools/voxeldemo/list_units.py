import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import re, sys, os
def parse(path):
    d = {}; cur = None
    for line in open(path, 'r', errors='replace'):
        line = line.split(';')[0].strip()
        if not line: continue
        m = re.match(r'\[(.+)\]', line)
        if m: cur = m.group(1); d.setdefault(cur, {}); continue
        if '=' in line and cur:
            k, v = line.split('=', 1); d[cur][k.strip()] = v.strip()
    return d
R = parse(r'C:\Westwood\SUN\rules.ini'); A = parse(r'C:\Westwood\SUN\art.ini')
vox = set(os.listdir((_SUN_DEV.replace("/", "\\") + '\\modernization\\graphics\\voxels')))
for sec in ('VehicleTypes', 'AircraftTypes'):
    print('==', sec)
    for k, v in R.get(sec, {}).items():
        r = R.get(v, {}); a = A.get(v, {})
        img = (a.get('Image') or r.get('Image') or v).upper()
        print(f"{v:8} img={img:8} name={r.get('Name','?'):28} ui={r.get('UIName','?'):24} owner={r.get('Owner','')[:22]:22} voxel={a.get('Voxel', r.get('Voxel','?'))} turret={r.get('Turret','')} "
              f"{'HAVE' if img in vox else 'nofile'} {'BARL' if img+'BARL' in vox else ''} {'TUR' if img+'TUR' in vox else ''}")
