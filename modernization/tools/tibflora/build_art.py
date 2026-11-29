"""build_art.py: writes the 100 mutated tree SHPs (TREEnnTI/TREEnnTC .TEM/.SNO) loose into
C:\\Westwood\\SUN (or %TIBFLORA_OUT%), prints the tree -> Firestorm flora mapping and writes the
YRPARITY.INI block for the 50 terrain types (yrparity_block.ini; apply with append_ini.py)."""
import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
from flora import *
import flora
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\tools\\garbarr'))
from common import parse
import collections

HERE = os.path.dirname(os.path.abspath(__file__)) + os.sep
R = collections.OrderedDict()
for f in ('rules.ini', 'firestrm.ini', 'YRPARITY.INI'):
    if os.path.exists(G + f):
        parse(G + f, R)

# every FONA must still draw with the fudge the stage-2 art is authored for
for n in FONAS:
    assert int(R.get(n, {}).get('YDrawFudge', FUDGE)) == FUDGE, n

flora.PLANS = match_all()
written = 0
for n in NAMES:
    for th in ('T', 'A'):
        for st in (1, 2):
            W, H, fr = mutate(n, th, st)
            path = OUT_SHP + n + SUFFIX[st] + '.' + EXT[th]
            write_shp(path, W, H, fr)
            W2, H2, f2 = read_shp(path)
            assert (W2, H2, len(f2)) == (W, H, len(fr)) and f2[0]['pix'] == fr[0]['pix'], path
            written += 1
print('wrote', written)


def plan_text(plan):
    if plan is None:
        return 'restyled crystallized (no FONA silhouette)'
    return ' + '.join(p[0] for p in plan)


lines = []
for n in NAMES:
    print('%s  temperate: %-26s snow: %s' % (n, plan_text(flora.PLANS[(n, 'T')]), plan_text(flora.PLANS[(n, 'A')])))

lines = ['[TerrainTypes]']
k = 300
for n in NAMES:
    for st in (1, 2):
        lines.append('%d=%s%s' % (k, n, SUFFIX[st]))
        k += 1
lines.append('')
for n in NAMES:
    sec = R.get(n, {})
    tb = sec.get('TemperateOccupationBits', '7')
    sb = sec.get('SnowOccupationBits', '7')
    lines.append('[%s]' % n)
    lines.append('TiberiumMutatesTo=%sTI' % n)
    lines.append('')
    for st in (1, 2):
        name = n + SUFFIX[st]
        lines.append('[%s]' % name)
        if st == 1:
            lines.append('Name=Tiberium-Blighted Tree')
        else:
            pt, pa = flora.PLANS[(n, 'T')], flora.PLANS[(n, 'A')]
            lines.append('; art: temperate %s / snow %s' % (plan_text(pt), plan_text(pa)))
            lines.append('Name=Tiberium Flora')
        lines.append('IsFlammable=%s' % ('yes' if st == 1 else 'no'))
        lines.append('TemperateOccupationBits=%s' % tb)
        lines.append('SnowOccupationBits=%s' % sb)
        lines.append('Theater=yes')
        lines.append('Foundation=1x1')
        if fudge(st):
            lines.append('YDrawFudge=%d' % fudge(st))
        lines.append('TiberiumFloraStage=%d' % st)
        if st == 1:
            lines.append('TiberiumMutatesTo=%sTC' % n)
        lines.append('')
open(HERE + 'yrparity_block.ini', 'w').write('\n'.join(lines))
print('ini lines', len(lines))
