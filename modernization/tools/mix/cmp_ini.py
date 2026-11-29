import sys, collections
def parse(path):
    d = collections.OrderedDict(); sec = None; dup = []
    for line in open(path, 'rb').read().decode('latin-1').splitlines():
        line = line.split(';', 1)[0].strip()
        if not line: continue
        if line.startswith('['):
            sec = line[1:line.find(']')].strip()
            if sec in d: dup.append(sec)
            d.setdefault(sec, collections.OrderedDict())
        elif sec and '=' in line:
            k, v = line.split('=', 1); d[sec][k.strip()] = v.strip()
    return d, dup
a, da = parse(sys.argv[1]); b, db = parse(sys.argv[2])
print('dup sections A', da[:30]); print('dup sections B', db[:30])
print('sections A', len(a), 'B', len(b))
miss = [s for s in a if s not in b]; extra = [s for s in b if s not in a]
print('missing in B:', len(miss), miss[:80]); print('extra in B:', len(extra), extra[:80])
nd = 0
for s in a:
    if s in b:
        for k, v in a[s].items():
            if k not in b[s]: print('  [%s] %s removed (was %s)' % (s, k, v)); nd += 1
            elif b[s][k] != v: print('  [%s] %s: %s -> %s' % (s, k, v, b[s][k])); nd += 1
        for k, v in b[s].items():
            if k not in a[s]: print('  [%s] +%s=%s' % (s, k, v)); nd += 1
print('key diffs', nd)
