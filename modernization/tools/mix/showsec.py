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
A = collections.OrderedDict()
parse(G + 'art.ini', A)
keys = sys.argv[2].split(',') if len(sys.argv) > 2 and sys.argv[2] != '*' else None
for s in sys.argv[1].split(','):
    r = R.get(s); a = A.get(s)
    if keys: r = {k: v for k, v in (r or {}).items() if k in keys}; a = {k: v for k, v in (a or {}).items() if k in keys}
    print('[%s] R=%s\n     A=%s' % (s, dict(r) if r is not None else 'ABSENT', dict(a) if a is not None else 'ABSENT'))
