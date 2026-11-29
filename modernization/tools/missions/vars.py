"""Cross-reference local and global variables of every campaign map.

For each variable: who reads it (trigger events), who sets and clears it (trigger actions and team
scripts), and its starting value. A variable that is read as 'set' but is never set and starts
clear marks a trigger that cannot fire; the same for 'clear' variables that start set and are never cleared
are harmless, so only the first kind is listed as a finding.

Run: py -I vars.py   (writes _vars.txt next to the per-map tables)
"""
import sys, os, collections
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.argv = sys.argv[:1]
import mapdump as M

TM_SET_GLOBAL, TM_CLEAR_GLOBAL, TM_SET_LOCAL, TM_CLEAR_LOCAL = 12, 38, 39, 40
TM_SCRIPT, TM_TEAMCHANGE = 17, 18


def main():
    out = []
    findings = []
    for name in M.MAPS:
        data, src = M.F.get(name)
        ini = M.parse_ini(data.decode('latin1'))
        trig = ini.get('TRIGGERS', {})
        evs = ini.get('EVENTS', {})
        acts = ini.get('ACTIONS', {})
        names = {}
        init = {}
        for k, v in ini.get('VARIABLENAMES', {}).items():
            if k == '__name__':
                continue
            t = M.split(v)
            names[int(k)] = t[0]
            init[int(k)] = int(t[1]) if len(t) > 1 and t[1].lstrip('-').isdigit() else 0
        # scripts that some team type uses
        used_scripts = set()
        for k, v in ini.get('TEAMTYPES', {}).items():
            if k == '__name__':
                continue
            sec = ini.get(v.upper(), {})
            if sec.get('SCRIPT'):
                used_scripts.add(sec['SCRIPT'].upper())
        reads = {'L': collections.defaultdict(list), 'G': collections.defaultdict(list)}
        sets = {'L': collections.defaultdict(list), 'G': collections.defaultdict(list)}
        clears = {'L': collections.defaultdict(list), 'G': collections.defaultdict(list)}
        for tid, tv in trig.items():
            if tid == '__name__':
                continue
            tn = M.split(tv)[2]
            for ev in M.parse_events(evs, tid):
                if ev[0] in (36, 37):
                    reads['L'][int(ev[2])].append((tid, tn, 'set' if ev[0] == 36 else 'clear'))
                if ev[0] in (27, 28):
                    reads['G'][int(ev[2])].append((tid, tn, 'set' if ev[0] == 27 else 'clear'))
            for ac in M.parse_actions(acts, tid):
                if ac[0] == '?':
                    continue
                a = int(ac[0])
                if a == 56:
                    sets['L'][int(ac[2])].append('trigger ' + tid)
                elif a == 57:
                    clears['L'][int(ac[2])].append('trigger ' + tid)
                elif a == 28:
                    sets['G'][int(ac[2])].append('trigger ' + tid)
                elif a == 29:
                    clears['G'][int(ac[2])].append('trigger ' + tid)
        for sid_k, sid in ini.get('SCRIPTTYPES', {}).items():
            if sid_k == '__name__':
                continue
            sec = ini.get(sid.upper(), {})
            live = sid.upper() in used_scripts
            for k, v in sec.items():
                if k in ('NAME', '__name__'):
                    continue
                t = M.split(v)
                if len(t) < 2:
                    continue
                try:
                    a, p = int(t[0]), int(t[1])
                except ValueError:
                    continue
                tag = 'script %s%s' % (sid, '' if live else ' (unused)')
                if a == TM_SET_LOCAL:
                    sets['L'][p].append(tag)
                elif a == TM_CLEAR_LOCAL:
                    clears['L'][p].append(tag)
                elif a == TM_SET_GLOBAL:
                    sets['G'][p].append(tag)
                elif a == TM_CLEAR_GLOBAL:
                    clears['G'][p].append(tag)
        out.append('== %s' % name)
        for kind, label in (('L', 'local'), ('G', 'global')):
            ids = sorted(set(reads[kind]) | set(sets[kind]) | set(clears[kind]))
            for i in ids:
                nm = names.get(i, '') if kind == 'L' else ''
                start = init.get(i, 0) if kind == 'L' else '?'
                out.append('  %s %-2d %-22s start=%s reads=%d sets=%s clears=%s' % (
                    label, i, nm, start, len(reads[kind][i]), ','.join(sets[kind][i]) or '-', ','.join(clears[kind][i]) or '-'))
                if kind == 'L':
                    for (tid, tn, what) in reads[kind][i]:
                        if what == 'set' and not sets[kind][i] and not init.get(i, 0):
                            findings.append('%s local %d (%s) is waited on by %s "%s" but nothing sets it' % (name, i, nm, tid, tn))
                        if what == 'clear' and not clears[kind][i] and init.get(i, 0):
                            findings.append('%s local %d (%s) is waited on clear by %s "%s" but starts set and nothing clears it' % (name, i, nm, tid, tn))
                else:
                    for (tid, tn, what) in reads[kind][i]:
                        if what == 'set' and not sets[kind][i]:
                            findings.append('%s global %d is waited on set by %s "%s" but this map never sets it (may be carried over)' % (name, i, tid, tn))
    out.append('')
    out.append('FINDINGS (%d)' % len(findings))
    out.extend(findings)
    text = '\n'.join(out)
    open(os.path.join(M.OUT, '_vars.txt'), 'w', encoding='utf8').write(text + '\n')
    print('\n'.join(['FINDINGS (%d)' % len(findings)] + findings))


main()
