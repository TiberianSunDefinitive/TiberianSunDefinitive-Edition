"""One row per campaign map: houses, speech and text resolution, speech muting, dead variables, unattached tags.

Run: py -I summary.py   (writes _summary.md next to the per-map tables)
"""
import sys, os, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.argv = sys.argv[:1]
import mapdump as M

rows = []
for name in M.MAPS:
    data, src = M.F.get(name)
    ini = M.parse_ini(data.decode('latin1'))
    basic = ini.get('BASIC', {})
    hs = [v for k, v in ini.get('HOUSES', {}).items() if k != '__name__']
    low = [h.upper() for h in hs]
    oneway = 0
    unknown = 0
    masks = {}
    for i, h in enumerate(hs):
        m = 1 << i
        for a in [x.strip() for x in ini.get(h.upper(), {}).get('ALLIES', '').split(',') if x.strip()]:
            if a.upper() in low:
                m |= 1 << low.index(a.upper())
            else:
                unknown += 1
        masks[i] = m
    for i in masks:
        for j in masks:
            if i != j and (masks[i] >> j) & 1 and not (masks[j] >> i) & 1:
                oneway += 1
    trig = ini.get('TRIGGERS', {})
    evs = ini.get('EVENTS', {})
    acts = ini.get('ACTIONS', {})
    tags = ini.get('TAGS', {})
    n_trig = len(trig) - 1
    speech = text = missing = 0
    dis = ena = 0
    lose_speech = 0
    tut = M.load_tutorial()
    tut_fs = tut.get('expand01', {})
    tut_ts = tut.get('TIBSUN.MIX>LOCAL.MIX', {})
    for tid in trig:
        if tid == '__name__':
            continue
        al = [a for a in M.parse_actions(acts, tid) if a[0] != '?']
        for a in al:
            n = int(a[0])
            if n == 21:
                speech += 1
                f, vn = M.vox_of(a[2])
                side = 2 if (basic.get('SPEECHSIDE') or basic.get('PLAYER', 'GDI')).upper().startswith('NOD') else 1
                if not M.F.has_speech(f, side):
                    missing += 1
            elif n == 11:
                text += 1
                if not (tut_fs.get(a[2]) or tut_ts.get(a[2])):
                    missing += 1
            elif n == 102:
                dis += 1
            elif n == 103:
                ena += 1
    attached = set()
    for sec in ['STRUCTURES', 'UNITS', 'INFANTRY', 'AIRCRAFT', 'TERRAIN', 'CELLTAGS']:
        for k, v in ini.get(sec, {}).items():
            if k == '__name__':
                continue
            for x in M.split(v) if sec != 'CELLTAGS' else [v]:
                if x.upper() in tags:
                    attached.add(x.upper())
    unatt = 0
    for tid, tv in tags.items():
        if tid == '__name__' or tid in attached:
            continue
        tr = M.split(tv)[2].upper()
        evl = [e[0] for e in M.parse_events(evs, tr) if e[0] != '?']
        # tags that wait on time, variables, houses or the map need no attachment
        if evl and all(e in (1, 4, 6, 7, 29, 33, 34, 35, 38, 39, 40, 41, 42, 43, 44, 48, 53, 54, 55, 25, 26, 31) for e in evl):
            unatt += 1
    rows.append((name, basic.get('NAME', ''), len(hs), oneway, unknown, n_trig, speech, text, missing, dis, ena, unatt))

out = ['| Map | Name | Houses | One-way allies | Unknown allies | Triggers | Speech | Text | Unresolved | Mute/unmute | Object tags with no object |',
       '| --- | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- | ---: |']
for r in rows:
    out.append('| %s | %s | %d | %d | %d | %d | %d | %d | %d | %d/%d | %d |' % r)
text = '\n'.join(out)
open(os.path.join(M.OUT, '_summary.md'), 'w', encoding='utf8').write(text + '\n')
print(text.encode('ascii','replace').decode())
