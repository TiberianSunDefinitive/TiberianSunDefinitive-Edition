"""contact.py [check]: contact sheets of every garrisonable type with ring + barricades + flag.
Each type: garrisoned by 1, half, full, and damaged (half). Writes 1x and 2x sheets.
'check' instead writes check_*.png (full occupancy only, one tile per type) for quick review."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
from compose import *

OUTDIR = (_SUN_DEV.replace("/", "\\") + '\\modernization\\assets\\garrison_barricades') + '\\'
check = 'check' in sys.argv
only = [a for a in sys.argv[1:] if a != 'check']
types = [b for b in garrisonables() if not only or b['name'] in only]


def states(b):
    m = b['maxocc']
    half = (m + 1) // 2
    return [(1, False, 'GARRISONED BY 1'), (half, False, 'HALF %d' % half), (m, False, 'FULL %d' % m), (half, True, 'DAMAGED %d' % half)]


for th, tname, pick in (('T', 'temperate', lambda b: theater_file(b['image'], 'T')),
                        ('A', 'snow', lambda b: theater_file(b['image'], 'A'))):
    tiles = []
    for i, b in enumerate([b for b in types if pick(b)]):
        hn, rgb = HOUSES[i % len(HOUSES)]
        sts = states(b)
        if check:
            sts = [sts[2]]
        for k, (occ, dmg, what) in enumerate(sts):
            cv, ns = tile(b, th, occ, dmg, rgb, flagstage=(i + k) % 7)
            label(cv, ('%s %s MAX %d SLOTS %d' % (b['name'], hn, b['maxocc'], ns)) if k == 0 else what,
                  (255, 230, 140) if k == 0 else (200, 200, 210))
            if k == 0 and not check:
                text(cv, 2, cv.h - 7, what, (200, 200, 210))
            tiles.append(cv)
    if not tiles:
        continue
    if check:
        s = sheet(tiles, 6)
        s.save(OUTDIR + '..\\..\\tools\\garbarr\\check_%s.png' % tname, 1)
        print('check', tname, s.w, s.h)
        continue
    s = sheet(tiles, 8)
    s.save(OUTDIR + 'contact_sheet_%s_1x.png' % tname, 1)
    s.save(OUTDIR + 'contact_sheet_%s_2x.png' % tname, 2)
    print(tname, s.w, s.h)
