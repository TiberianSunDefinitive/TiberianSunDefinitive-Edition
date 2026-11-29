import sys, collections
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
A = collections.OrderedDict(); parse(G + 'art.ini', A)
lst = sys.argv[1]
pat = sys.argv[2].lower() if len(sys.argv) > 2 else ''
for k, v in R.get(lst, {}).items():
    s = R.get(v, {})
    line = '%s: %s | %s' % (v, s.get('Name', ''), ' '.join('%s=%s' % (a, b) for a, b in s.items() if a in ('Owner','TechLevel','Capturable','Hospital','Armory','Ammo','Prerequisite','Image','Cost','Insignificant','Strength','UnitRepair','BuildLimit')))
    art = A.get(s.get('Image', v), {})
    line += ' || art: ' + ' '.join('%s=%s' % (a, b) for a, b in art.items() if a in ('Foundation','Image','Buildup','Theater','NewTheater','ActiveAnim'))
    if pat in line.lower(): print(line)
