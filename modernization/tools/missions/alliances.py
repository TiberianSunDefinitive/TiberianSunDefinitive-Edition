"""Check the Allies= lines of every campaign map: names that are not houses, and one-way alliances.

The engine applies each house's list as written (HouseClass::Read_INI), so a one-way list stays one-way. This
prints what a map declares so it can be compared against what the running game logs at load time
('[AI] ... allies 0x..' lines in Debug/*.LOG, bit n = house n of the [Houses] list).

Run: py -I alliances.py
"""
import sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
sys.argv = sys.argv[:1]
import mapdump as M

out = []
for name in M.MAPS:
    data, src = M.F.get(name)
    ini = M.parse_ini(data.decode('latin1'))
    hs = [v for k, v in ini.get('HOUSES', {}).items() if k != '__name__']
    low = [h.upper() for h in hs]
    masks = {}
    for i, h in enumerate(hs):
        al = [x.strip() for x in ini.get(h.upper(), {}).get('ALLIES', '').split(',') if x.strip()]
        m = 0
        for a in al:
            if a.upper() not in low:
                out.append('%s: house %s lists unknown ally "%s"' % (name, h, a))
            else:
                m |= 1 << low.index(a.upper())
        masks[i] = m | (1 << i)
    for i in masks:
        for j in masks:
            if i != j and (masks[i] >> j) & 1 and not (masks[j] >> i) & 1:
                out.append('%s: %s allies %s but %s does not ally back (one-way, as stock)' % (name, hs[i], hs[j], hs[j]))
    if len(hs) > 32:
        out.append('%s: %d houses, more than the 32 bits of the alliance mask' % (name, len(hs)))
    out.append('%s: %d houses; masks %s' % (name, len(hs), ' '.join('%d=0x%X' % (i, masks[i] & ~(1 << i)) for i in masks)))
text = '\n'.join(out)
open(os.path.join(M.OUT, '_alliances.txt'), 'w').write(text + '\n')
print('\n'.join(l for l in out if 'masks' not in l)[:6000])
