import os as _sun_os, sys as _sun_sys  # single path setting: modernization/paths.json via tools/sunpaths.py
_sun_d = _sun_os.path.dirname(_sun_os.path.abspath(__file__))
while _sun_os.path.basename(_sun_d).lower() != "modernization" and _sun_os.path.dirname(_sun_d) != _sun_d:
    _sun_d = _sun_os.path.dirname(_sun_d)
_sun_sys.path.append(_sun_os.path.join(_sun_d, "tools"))
try:
    from sunpaths import DEV as _SUN_DEV
except ImportError:
    _SUN_DEV = _sun_os.environ.get("SUN_DEV_DIR", "C:/Westwood/SUN")
import pickle, sys, os
sys.path.insert(0, (_SUN_DEV.replace("/", "\\") + '\\modernization\\snapshots\\pre-buildanim2\\tools'))
from mixread import tsid
index, store = pickle.load(open('index.pkl', 'rb'))
cands = '''RULES ART ARTFS ARTE FIRESTRM SOUND SOUND01 SOUNDFS EVA EVA01 EVAFS THEME THEMEFS THEME01 AI AIFS AIE BATTLE BATTLEFS BATTLE01 BATTLEE MISSION MISSION1 MISSIONFS MISSION01
TUTORIAL KEYBOARD VOXELANIM VOXELANIMS MPMODES MPMAPS MISSIONS MAPS SIDEBAR MENU GMENU WEAPONS CREDITS INTRO SPEECH ANIM ANIMS COLORS PALETTE MOVIES MAPSEL MAPSELFS
SHELL TMCJ4F MAPSELECT DIALOG STRINGS CAMPAIGN TUTORIALFS TUTORIAL01 MULTI SKIRMISH DROPSHIP DROPSHIP01 LOADOUT INFANTRY NAMES MOVIESFS MPMODESFS'''.split()
os.makedirs('ini', exist_ok=True)
found = {}
for n in cands:
    i = tsid(n + '.INI')
    if i in index:
        for c, sz in index[i]:
            d = store.get(c, {}).get(i)
            fn = 'ini/%s__%s.INI' % (c.replace('/', '_'), n)
            if d: open(fn, 'wb').write(d)
            print(n, c, sz)
            found[i] = n
# unidentified text entries
for c, e in store.items():
    for i, d in e.items():
        if d and d[:1] in (b'[', b';') and i not in found:
            fn = 'ini/%s__%08X.txt' % (c.replace('/', '_'), i)
            open(fn, 'wb').write(d)
            print('UNNAMED', c, '%08X' % i, len(d), d[:40])
