"""Tabulate which trigger event and action types the campaign maps use, and which houses use them.

Run: py -I usage.py   (writes _usage.txt next to the per-map tables)
"""
import sys, os, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.argv = sys.argv[:1]
import mapdump as M


def main():
    ev_use = collections.defaultdict(lambda: collections.defaultdict(int))
    ac_use = collections.defaultdict(lambda: collections.defaultdict(int))
    tag_rep = collections.Counter()
    for name in M.MAPS:
        data, src = M.F.get(name)
        ini = M.parse_ini(data.decode('latin1'))
        trig = ini.get('TRIGGERS', {})
        evs = ini.get('EVENTS', {})
        acts = ini.get('ACTIONS', {})
        for tid in trig:
            if tid == '__name__':
                continue
            for ev in M.parse_events(evs, tid):
                if ev[0] != '?':
                    ev_use[ev[0]][name] += 1
            for ac in M.parse_actions(acts, tid):
                if ac[0] != '?':
                    ac_use[int(ac[0])][name] += 1
        for tid, tv in ini.get('TAGS', {}).items():
            if tid != '__name__':
                tag_rep[tv.split(',')[0]] += 1
    out = []
    out.append('EVENTS used by campaign maps (type, name, uses, maps)')
    for t in sorted(ev_use):
        out.append('  %2d %-34s %4d uses in %2d maps' % (t, M.ev_name(t), sum(ev_use[t].values()), len(ev_use[t])))
    out.append('')
    out.append('ACTIONS used by campaign maps (type, name, uses, maps)')
    for t in sorted(ac_use):
        out.append('  %3d %-36s %4d uses in %2d maps' % (t, M.act_name(t), sum(ac_use[t].values()), len(ac_use[t])))
    out.append('')
    out.append('Tag repeat types: %s' % dict(tag_rep))
    text = '\n'.join(out)
    open(os.path.join(M.OUT, '_usage.txt'), 'w').write(text + '\n')
    print(text)


main()
