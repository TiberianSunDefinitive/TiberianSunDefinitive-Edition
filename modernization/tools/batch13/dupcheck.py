import sys, collections
G = 'C:\\Westwood\\SUN\\'
names = set(s.lower() for s in sys.argv[1].split(','))
for f in ('rules.ini', 'firestrm.ini', 'YRPARITY.INI', 'art.ini'):
    seen = collections.Counter(); sec = None; keys = collections.defaultdict(collections.Counter)
    for n, line in enumerate(open(G + f, 'rb').read().decode('latin-1').splitlines(), 1):
        s = line.split(';', 1)[0].strip()
        if s.startswith('['):
            sec = s[1:s.find(']')].strip(); seen[sec.lower()] += 1
            if sec.lower() in names: print(f, n, 'section', sec, 'occurrence', seen[sec.lower()])
        elif sec and '=' in s and sec.lower() in names:
            k = s.split('=', 1)[0].strip(); keys[sec][k] += 1
            if keys[sec][k] > 1: print(f, n, 'DUP KEY', sec, k)
    for k, v in seen.items():
        if v > 1 and k in names: print(f, 'DUP SECTION', k, v)
