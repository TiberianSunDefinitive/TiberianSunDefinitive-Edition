"""Add the one-lane bridge (OLOBRDG) to the game data: the [OverlayTypes] lines and the 32 sections of YRPARITY.INI and the 64 pictures.

  py -I onelane_apply.py [--to DIR]     DIR holds EXPAND99 and PCACHE (default: <DEV>/game-src)

Run on game-src at the release that merges branch onelane-4501, not before: the test of an engine without the branch counts
the overlay list. Safe to run twice. The engine finds the set by its place in the list (slots 212..243), so nothing may be
added between NLOBRDGE4 and OLOBRDG01.
"""
import os, re, shutil, sys
HERE = os.path.dirname(os.path.abspath(__file__)); M = os.path.dirname(os.path.dirname(HERE)); DEV = os.path.dirname(M)
to = sys.argv[sys.argv.index('--to')+1] if '--to' in sys.argv else os.path.join(DEV, 'game-src')
ini = os.path.join(to, 'EXPAND99', 'YRPARITY.INI'); raw = open(ini, 'rb').read(); nl = b'\r\n' if b'\r\n' in raw else b'\n'
names = [f'OLOBRDG{i:02d}' for i in range(1, 29)]+[f'OLOBRDGE{i}' for i in range(1, 5)]
if b'=OLOBRDG01' in raw: print('YRPARITY.INI already has the set')
else:
    last = re.findall(rb'(?m)^(\d+)=NLOBRDGE4[ \t]*\r?\n', raw); assert len(last) == 1
    n = int(last[0]); line = re.search(rb'(?m)^\d+=NLOBRDGE4[ \t]*\r?\n', raw)
    assert not re.match(rb'\d+=', raw[line.end():]), 'another overlay follows NLOBRDGE4'
    lst = nl.join(b'%d=%s' % (n+1+k, s.encode()) for k, s in enumerate(names))+nl
    sec = []
    for k, s in enumerate(names):
        end = k >= 28; gap = k in (26, 27)
        t = [f'[{s}]', f'Image={s}', 'Name=One-Lane Low Bridge'+(f' End {k-27}' if end else ''), 'Land=Road', 'RadarColor=116,88,58',
             'NoUseTileLandType='+('false' if gap else 'true')]+([] if end else ['RadarInvisible='+('true' if gap else 'false')])+['Theater=yes', 'DemandLoad=true', '']
        sec += t
    at = re.search(rb'(?m)^\[NLOBRDGE4\][^\[]*', raw); assert at and at.start() > line.end()
    raw = raw[:line.end()]+lst+raw[line.end():at.end()]+nl.join(x.encode() for x in sec)+nl+raw[at.end():]
    open(ini, 'wb').write(raw); print('YRPARITY.INI:', len(names), 'overlays from', n+1)
src = os.path.join(M, 'graphics', 'onelane_bridge', 'stage', 'PCACHE'); k = 0
for s in names:
    for t in ('TEM', 'SNO'): shutil.copyfile(os.path.join(src, f'{s}.{t}'), os.path.join(to, 'PCACHE', f'{s}.{t}')); k += 1
print(k, 'pictures')
