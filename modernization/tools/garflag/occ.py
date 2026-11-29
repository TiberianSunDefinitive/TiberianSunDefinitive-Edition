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
for sec, kv in R.items():
    if kv.get('CanBeOccupied', '').lower() in ('yes', 'true', '1'):
        img = kv.get('Image', sec)
        art = A.get(img, {})
        print(sec, img, {k: v for k, v in art.items() if k in ('Foundation','Height','TerrainPalette','Theater','NewTheater','Remapable')}, kv.get('MaxNumberOccupants', ''))

