"""Summarises [VIEWDIAG_OBJ] lines of a debug log: viewdiag_summary.py debug.log [shot]. One row per object that was not
drawn the plain way, grouped by the distinct event set."""
import re, sys, collections
log = sys.argv[1]
want = int(sys.argv[2]) if len(sys.argv) > 2 else None
rows = []
for line in open(log, errors='replace'):
    if '[VIEWDIAG_OBJ]' not in line: continue
    f = dict(re.findall(r'(\w+)=(\S+)', line.split('[VIEWDIAG_OBJ]')[1].split('events=')[0]))
    ev = line.split('events=')[1].strip().split(' ')
    # distinct events, recs reduced to min..max
    d = collections.OrderedDict()
    for e in ev:
        k, _, v = e.rpartition('=')
        try: d.setdefault(k, set()).add(int(v))
        except ValueError: pass
    f['ev'] = '; '.join(f'{k}={min(v)}..{max(v)}' if min(v) != max(v) else f'{k}={min(v)}' for k, v in d.items())
    f['raw'] = line
    rows.append(f)
shots = sorted({int(r['shot']) for r in rows})
for s in shots:
    if want is not None and s != want: continue
    sel = [r for r in rows if int(r['shot']) == s]
    print(f'--- shot {s}: {len(sel)} objects')
    groups = collections.defaultdict(list)
    for r in sel:
        key = (r['kind'], r['ev'], 'local' if r['local_true'] == '1' else 'OUTSIDE', 'view' if r['in_view'] == '1' else 'offview')
        groups[key].append(r)
    for key, rs in sorted(groups.items(), key=lambda kv: -len(kv[1])):
        names = collections.Counter(r['type'] for r in rs)
        print(f'{len(rs):4d} {key[0]:9s} {key[2]:7s} {key[3]:7s} {key[1]}  e.g. {dict(names.most_common(4))}')
