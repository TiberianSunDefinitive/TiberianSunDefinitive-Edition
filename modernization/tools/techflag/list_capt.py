"""List capturable building types from the merged rules (rules.ini + firestrm.ini + YRPARITY.INI)."""
import collections
def parse(path, d):
    sec = None
    for line in open(path, 'rb').read().decode('latin-1').splitlines():
        line = line.split(';', 1)[0].strip()
        if not line: continue
        if line.startswith('['):
            sec = line[1:line.find(']')].strip(); d.setdefault(sec, collections.OrderedDict())
        elif sec and '=' in line:
            k, v = line.split('=', 1); d[sec][k.strip()] = v.strip()
    return d
G = 'C:\\Westwood\\SUN\\'
R = collections.OrderedDict()
for f in ('rules.ini', 'firestrm.ini', 'YRPARITY.INI'): parse(G + f, R)
A = parse(G + 'art.ini', collections.OrderedDict())
names = list(R.get('BuildingTypes', {}).values())
for n in names:
    r = R.get(n, {})
    if r.get('Capturable', 'no').lower()[:1] in 'yt1':
        a = A.get(r.get('Image', n), A.get(n, {}))
        print('%-10s owner=%-24s img=%-9s found=%-4s occ=%-4s tech=%-4s name=%s | art: %s' % (
            n, r.get('Owner', ''), r.get('Image', n), a.get('Foundation', ''), r.get('CanBeOccupied', ''),
            r.get('TechLevel', ''), r.get('Name', ''), {k: v for k, v in a.items() if k in ('Foundation', 'Theater', 'NewTheater', 'ActiveAnim', 'ActiveAnimTwo', 'Remapable', 'TerrainPalette', 'Buildup')}))
