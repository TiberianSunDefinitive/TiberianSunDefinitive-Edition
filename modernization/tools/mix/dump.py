import sys, collections, re
def parse(path, d=None):
    d = d if d is not None else collections.OrderedDict()
    sec = None
    for line in open(path, 'rb').read().decode('latin-1').splitlines():
        raw = line
        line = line.split(';', 1)[0].strip()
        if not line: continue
        if line.startswith('['):
            sec = line[1:line.find(']')].strip(); d.setdefault(sec, collections.OrderedDict())
        elif sec and '=' in line:
            k, v = line.split('=', 1); d[sec][k.strip()] = v.strip()
    return d
I = 'ini/'
R = parse(I + 'EXPAND01.MIX__RULES.INI'); R = parse(I + 'EXPAND01.MIX__FIRESTRM.INI', R)
RT = parse(I + 'TIBSUN.MIX_A8548FD9__RULES.INI')
A = parse(I + 'EXPAND01.MIX__ART.INI'); A = parse(I + 'EXPAND01.MIX__ARTFS.INI', A)
which = sys.argv[1]
for s in sys.argv[2:]:
    src = {'R': R, 'A': A, 'T': RT}[which]
    print('[%s]' % s, dict(src.get(s, {})) if s in src else 'ABSENT')
