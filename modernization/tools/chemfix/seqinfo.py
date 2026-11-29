"""seqinfo.py SHP... : frame count, header size, empty frames, per-block bbox stats against E1Sequence."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import sys, collections
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\batch11'))
from tslib import read_shp
SEQ = collections.OrderedDict([('Ready', (0, 1, 1)), ('Prone', (86, 1, 6)), ('Walk', (8, 6, 6)), ('FireUp', (164, 6, 6)),
       ('Down', (260, 2, 2)), ('Crawl', (86, 6, 6)), ('Up', (276, 2, 2)), ('FireProne', (212, 6, 6)),
       ('Idle1', (56, 15, 0)), ('Idle2', (71, 14, 0)), ('Die1', (134, 15, 0)), ('Die2', (149, 15, 0))])
for p in sys.argv[1:]:
    W, H, fr = read_shp(p)
    n = len(fr); half = n // 2
    empty = [i for i, f in enumerate(fr) if not f['w'] or not f['h']]
    print(p, 'W,H', W, H, 'frames', n, 'half', half, 'empty', empty[:40], len(empty))
    for name, (a, c, j) in SEQ.items():
        fac = 8 if j else 1
        idx = [a + f * j + k for f in range(fac) for k in range(c)]
        mx = max(idx)
        cy = [fr[i]['y'] + fr[i]['h'] for i in idx if i < half and fr[i]['h']]
        print('  %-9s frames %3d-%3d  feetY min/max %s %s  heights %s' % (name, min(idx), mx, min(cy) if cy else '-', max(cy) if cy else '-',
              sorted(set(fr[i]['h'] for i in idx if i < half))[:6]))
    vals = collections.Counter()
    for f in fr[half:]: vals.update(v for v in f['pix'] if v)
    print('  shadow-half colours', vals.most_common(5))
    vals = collections.Counter()
    for f in fr[:half]: vals.update(v for v in f['pix'] if v)
    remap = sum(c for v, c in vals.items() if 16 <= v <= 31)
    print('  body colours: remap(16-31) px', remap, 'of', sum(vals.values()), 'top', vals.most_common(10))
