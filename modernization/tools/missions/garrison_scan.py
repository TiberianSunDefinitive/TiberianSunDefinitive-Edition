"""List campaign structures a garrison could change hands on, with the tags attached to them.

A garrison changes the owner of a CanBeOccupied civilian structure through BuildingClass::Captured, which also
runs TechnoClass::Record_The_Kill. This scan shows which campaign maps have a tagged garrisonable structure and
what its triggers do.

Run: py -I garrison_scan.py
"""
import sys, os, re, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.argv = sys.argv[:1]
import mapdump as M

yr = M.parse_ini(open(os.path.join(M.GAME, 'YRPARITY.INI'), encoding='latin1').read())
occ = sorted(k for k, v in yr.items() if v.get('CANBEOCCUPIED', '').lower() in ('yes', 'true', '1'))
occset = set(occ)
print('garrisonable types (YRPARITY.INI): %d' % len(occ))
print(' '.join(occ))
rows = []
for name in M.MAPS:
    data, src = M.F.get(name)
    ini = M.parse_ini(data.decode('latin1'))
    tags = ini.get('TAGS', {})
    trig = ini.get('TRIGGERS', {})
    evs = ini.get('EVENTS', {})
    acts = ini.get('ACTIONS', {})
    total = 0
    for k, v in ini.get('STRUCTURES', {}).items():
        if k == '__name__':
            continue
        t = M.split(v)
        if len(t) < 7:
            continue
        house, typ, tag = t[0], t[1], t[6]
        if typ.upper() in occset:
            total += 1
            if tag.upper() in tags:
                tv = M.split(tags[tag.upper()])
                tr = tv[2]
                evl = [M.ev_name(e[0]) for e in M.parse_events(evs, tr) if e[0] != '?']
                acl = [M.act_name(a[0]) for a in M.parse_actions(acts, tr) if a[0] != '?']
                rows.append((name, typ, house, tag, tv[0], trig.get(tr.upper(), '').split(',')[2] if tr.upper() in trig else '?', evl, acl))
    print('%-12s garrisonable structures: %d' % (name, total))
print()
for r in rows:
    print('%s %s owner=%s tag=%s persist=%s trigger="%s"\n    events=%s\n    actions=%s' % (r[0], r[1], r[2], r[3], r[4], r[5], ','.join(r[6]), ','.join(sorted(set(r[7])))))
