"""Puts the narrow elevated bridges into the game data, at the release that merges branch highbridge-4801 and not before.

  py -I highbridge_apply.py ART --ini DIR [--to DIR]

ART   what narrow_high_build.py and stock_wreck.py wrote: the tiles NHRD01..36 and the shapes NHBRDG, THBRDG, NHWRCK, THWRCK, HBWRCK, RBWRCK (.TEM .SNO)
--ini folder of the loose TEMPERAT.INI and SNOW.INI that the release carries (those of the half-height cliffs); the tile set goes at their end
--to  holds EXPAND99 and PCACHE (default: <DEV>/game-src); run onelane_apply.py on it first: the overlays follow OLOBRDGE4
Safe to run twice. The engine finds the overlays by their place in the list (244..247), so nothing may come between.
"""
import os, re, shutil, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE); DEV = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
from narrow_high_maps import theatre_ini, rules_ini
def opt(n, d=None): return sys.argv[sys.argv.index(n)+1] if n in sys.argv else d
art = sys.argv[1]; to = opt('--to', os.path.join(DEV, 'game-src')); ini = opt('--ini') or sys.exit(__doc__)
def change(path, f):
    s = open(path, 'rb').read().decode('latin1'); lf = '\r\n' not in s; n = f(s.replace('\r\n', '\n').replace('\n', '\r\n')); n = n.replace('\r\n', '\n') if lf else n
    if n == s: print(os.path.basename(path), 'already has the bridges'); return
    open(path, 'wb').write(n.encode('latin1')); print(os.path.basename(path), '+%d lines' % (n.count('\n')-s.count('\n')))
rules = os.path.join(to, 'EXPAND99', 'YRPARITY.INI'); s = open(rules, 'rb').read().decode('latin1'); last = re.search(r'(?m)^(\d+)=OLOBRDGE4[ \t]*\r?\n(\d+=\S+)?', s)
assert last, 'run onelane_apply.py first'; assert not last.group(2) or 'NHBRDGEW' in last.group(2), 'another overlay follows OLOBRDGE4'
files = ['NHRD%02d' % i for i in range(1, 37)]+['NHBRDG', 'THBRDG', 'NHWRCK', 'THWRCK', 'HBWRCK', 'RBWRCK']; files = [f+'.'+e for f in files for e in ('TEM', 'SNO')]
gone = [f for f in files if not os.path.exists(os.path.join(art, f))]; assert not gone, gone
change(rules, rules_ini)
for f in ('TEMPERAT.INI', 'SNOW.INI'): change(os.path.join(ini, f), theatre_ini)
for f in files: shutil.copyfile(os.path.join(art, f), os.path.join(to, 'PCACHE', f))
print(len(files), 'pictures')
