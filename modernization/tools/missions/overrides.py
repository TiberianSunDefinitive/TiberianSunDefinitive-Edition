"""Compare the loose rules, AI and art files in the game folder with the stock copies in the MIX archives.

No campaign map, trigger or AI file is overridden loose; this lists how far the loose rules differ from stock.

Run: py -I overrides.py
"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.argv = sys.argv[:1]
import mapdump as M

def stock(name):
    out = []
    for pn in ['expand01.mix', 'patch.mix']:
        m = M.F.top.get(pn)
        if m and m.has(name):
            out.append((pn, m.get(name)))
    for (pn, n), nm in M.F.nest.items():
        if nm.has(name):
            out.append((pn + '>' + n, nm.get(name)))
    return out

lines = []
for name in ['rules.ini', 'art.ini', 'AI.INI', 'AIFS.INI', 'firestrm.ini', 'TUTORIAL.INI']:
    p = os.path.join(M.GAME, name)
    loose = M.parse_ini(open(p, encoding='latin1').read()) if os.path.isfile(p) else None
    for src, data in stock(name):
        st = M.parse_ini(data.decode('latin1'))
        if loose is None:
            lines.append('%s: no loose copy; stock in %s' % (name, src))
            continue
        changed = added = removed = 0
        secs = []
        for sec, kv in loose.items():
            if sec not in st:
                added += 1
                continue
            d = 0
            for k, v in kv.items():
                if k == '__name__':
                    continue
                if k not in st[sec]:
                    d += 1
                elif st[sec][k] != v:
                    d += 1
            if d:
                changed += 1
                secs.append((sec, d))
        removed = sum(1 for s in st if s not in loose)
        lines.append('%s vs %s: %d sections changed, %d new, %d missing from loose' % (name, src, changed, added, removed))
        for s, d in secs:
            if s in ('GENERAL', 'GDI', 'NOD', 'COMBATDAMAGE', 'AUDIOVISUAL', 'IQ', 'DIFFICULTY', 'EASY', 'NORMAL', 'DIFFICULT', 'BASIC', 'SPECIAL', 'MULTIPLAYER', 'MULTIPLAYERDIALOG', 'CAMPAIGN'):
                lines.append('    [%s]: %d keys differ' % (s, d))
print('\n'.join(lines))
open(os.path.join(M.OUT, '_overrides.txt'), 'w').write('\n'.join(lines) + '\n')
